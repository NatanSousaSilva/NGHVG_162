#include "rclcpp/rclcpp.hpp"
#include "std_msgs/msg/string.hpp"
#include "ouvido/funcoes_auxiliares.hpp"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <portaudio.h>
#include <curl/curl.h>
#include <nlohmann/json.hpp>


class Ouvido_Node : public rclcpp::Node {
public:
    Ouvido_Node() : Node("ouvido_node"), stream_(nullptr) {
        // publishers
        pub_llm_ = this->create_publisher<std_msgs::msg::String>("ouvido/llm", 10);

        // =====
        PaError err = Pa_Initialize();
        if (err != paNoError) {
            RCLCPP_ERROR(this->get_logger(), "Erro ao inicializar PortAudio: %s", Pa_GetErrorText(err));
            return;
        }
        
        // configuração do microfone
        PaStreamParameters input_parameters; 
        input_parameters.device = Pa_GetDefaultInputDevice(); // mudar caso o dispositivo ja tenha um microfone padrao

        if (input_parameters.device == paNoDevice) {
            RCLCPP_ERROR(this->get_logger(), "Nenhum dispositivo de entrada de áudio encontrado.");
            return;
        }

        input_parameters.channelCount = 1;
        input_parameters.sampleFormat = paInt16; // 'int16'
        input_parameters.suggestedLatency = Pa_GetDeviceInfo(input_parameters.device)->defaultLowInputLatency;
        input_parameters.hostApiSpecificStreamInfo = nullptr; // configuração adicional de api caso queira...

        // abre o fluxo passando a função de callback estática
        err = Pa_OpenStream(
            &stream_,
            &input_parameters, 
            nullptr, // saida de aúdio
            16000, // 16000 Hz
            1600, // 100 ms
            paNoFlag,
            &Ouvido_Node::captar_audio,
            this // passa a instância atual ('this') como userData
        );

        if (err != paNoError) {
            RCLCPP_ERROR(this->get_logger(), "Erro ao abrir stream de áudio: %s", Pa_GetErrorText(err));
            return;
        }

        err = Pa_StartStream(stream_);
        if (err != paNoError) {
            RCLCPP_ERROR(this->get_logger(), "Erro ao iniciar stream de áudio: %s", Pa_GetErrorText(err));
        }

        //threads
        thread_consultar_api = std::thread(&Ouvido_Node::consultar_api, this);

        RCLCPP_INFO(this->get_logger(), "Ouvido inicializado");
    }

    ~Ouvido_Node() {
        if (stream_) {
            Pa_StopStream(stream_);
            Pa_CloseStream(stream_);
        }

        encerrar_thread = true;
        if (thread_consultar_api.joinable()) thread_consultar_api.join();

        Pa_Terminate();
    }

private:
    rclcpp::Publisher<std_msgs::msg::String>::SharedPtr pub_llm_;
    std::thread thread_consultar_api;
    
    PaStream *stream_;

    struct Audio_Info {
        size_t tamanho;
    };

    Buffer_SPSC<int16_t, 320000> buffer_audio;
    Buffer_SPSC<Audio_Info, 100> buffer_infos;

    size_t tamanho_audio_atual = 0;

    std::atomic<bool> encerrar_thread{false};

    bool validacao_fala_detectada = false;
    double limite_silencio_inicio = 1300.0;
    double limite_silencio_continuacao = 1050.0;

    size_t blocos_silencio = 0;
    const size_t blocos_silencio_max = 5;

    //--------
    void consultar_api(){
        std::vector<int16_t> buffer_processar;

        while (rclcpp::ok() && !encerrar_thread){
            Audio_Info info;

            if (!buffer_infos.pop(info)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }

            buffer_processar.clear();

            if (!buffer_audio.pop(buffer_processar, info.tamanho)) {
                RCLCPP_ERROR(this->get_logger(), "Não foi possível retirar o áudio completo do buffer!");
                continue;
            }

            if (buffer_processar.empty()) continue;

            const char* audio_bytes = reinterpret_cast<const char*>(buffer_processar.data());
            size_t bytes_count = buffer_processar.size() * sizeof(int16_t);

            CURL *curl = curl_easy_init();
            if (!curl) {
                RCLCPP_ERROR(this->get_logger(), "Falha ao inicializar CURL");
                return;
            }

            std::string response; 
            std::string url = "http://localhost:5000/api_ouvido"; 

            struct curl_slist *headers = nullptr;
            headers = curl_slist_append(headers, "Content-Type: application/octet-stream");

            curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
            curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
            curl_easy_setopt(curl, CURLOPT_POST, 1L);
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, audio_bytes);
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(bytes_count));
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);

            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, +[](void *contents, size_t size, size_t nmemb, void *userp) -> size_t{
                std::string *output = static_cast<std::string*>(userp);
                output->append(static_cast<char*>(contents), size * nmemb);
                return size * nmemb;
            });

            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

            CURLcode res = curl_easy_perform(curl);

            if (res != CURLE_OK) {
                RCLCPP_ERROR(this->get_logger(), "Falha na requisição cURL: %s", curl_easy_strerror(res));
                return;
            }

            curl_slist_free_all(headers);
            curl_easy_cleanup(curl);

            if (res == CURLE_OK && !response.empty()) {
                try {
                    auto json_response = nlohmann::json::parse(response);

                    if (json_response.contains("texto")) {
                        std::string texto_puro = json_response["texto"];

                        RCLCPP_INFO(this->get_logger(), "Texto extraído da API: %s", texto_puro.c_str());

                        auto msg = std_msgs::msg::String();
                        msg.data = texto_puro;
                        pub_llm_->publish(msg);

                        buffer_processar.clear();

                    } else {
                        RCLCPP_WARN(this->get_logger(), "Chave 'texto' não encontrada no JSON. Enviando resposta bruta.");
                        auto msg = std_msgs::msg::String();
                        msg.data = "FALA-BOCA: Ouve um problema na comunicação com minha ferramenta de identificação de voz";
                        pub_llm_->publish(msg);
                    }
                } catch (const nlohmann::json::parse_error& e) {
                    RCLCPP_INFO(this->get_logger(), "Resposta não é JSON (Texto Puro): %s", response.c_str());

                    auto msg = std_msgs::msg::String();
                    msg.data = "FALA-BOCA: Ouve um problema na comunicação com minha ferramenta de identificação de voz";
                    pub_llm_->publish(msg);
                }
            }
        }
    }

    static int captar_audio(const void *inputBuffer, void *, unsigned long framesPerBuffer, const PaStreamCallbackTimeInfo*, PaStreamCallbackFlags statusFlags, void *userData) {
        auto* node = static_cast<Ouvido_Node*>(userData);

        if (statusFlags) {
            RCLCPP_WARN(node->get_logger(), "Status de áudio com aviso/erro: %lu", statusFlags);
        }

        if (!inputBuffer) return paContinue;
        if (framesPerBuffer == 0) return paContinue;

        const int16_t* samples = static_cast<const int16_t*>(inputBuffer);
            
        double soma_quadrados = 0;
        for (unsigned long i = 0; i < framesPerBuffer; ++i) {
            soma_quadrados += samples[i] * samples[i];
        }
        double rms = std::sqrt(soma_quadrados / framesPerBuffer);
        double limite_atual = node->validacao_fala_detectada ? node->limite_silencio_continuacao : node->limite_silencio_inicio;

        if (rms > limite_atual) {
            node->blocos_silencio = 0;

            if (node->buffer_audio.push(samples, framesPerBuffer)) {
                node->tamanho_audio_atual += framesPerBuffer;
            } else {
                RCLCPP_ERROR(node->get_logger(),"Buffer de áudio cheio!");
            }
            node->validacao_fala_detectada = true;

            return paContinue;
        }
        
        if (!node->validacao_fala_detectada) return paContinue;

        node->blocos_silencio++;

        if (node->blocos_silencio < node->blocos_silencio_max) return paContinue;

        Audio_Info info;
        info.tamanho = node->tamanho_audio_atual;

        if (node->buffer_infos.push(info)) {
            node->tamanho_audio_atual = 0;
            node->blocos_silencio = 0;
            node->validacao_fala_detectada = false;
        } else {
            RCLCPP_ERROR(node->get_logger(), "Fila de informações de áudio cheia!");
        }
        return paContinue;
    }
};

int main(int argc, char * argv[]) {
    rclcpp::init(argc, argv);
    rclcpp::spin(std::make_shared<Ouvido_Node>());
    rclcpp::shutdown();
    return 0;
}
