#include "rclcpp/rclcpp.hpp"
#include <std_msgs/msg/string.hpp>
#include <curl/curl.h>
#include <fstream>
#include <string>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <cstdlib>

class Boca_Node : public rclcpp::Node {
public:
    Boca_Node() : Node("boca_node") {
        pasta = std::string(std::getenv("HOME")) + "/audio";
        std::filesystem::create_directories(pasta);

	    // subscriptions
        sub_cer_ = this->create_subscription<std_msgs::msg::String>(
            "cerebro/boca", 10,
            std::bind(&Boca_Node::callback_cerebro, this, std::placeholders::_1)
        );

        RCLCPP_INFO(this->get_logger(), "Boca inicializada");
    }

private:
    rclcpp::Subscription<std_msgs::msg::String>::SharedPtr sub_cer_;

    std::string pasta;

    void callback_cerebro(const std_msgs::msg::String::SharedPtr msg) {
        std::string texto = msg->data;
        std::string arquivo = pasta + "/audio_" +std::to_string(std::time(nullptr)) + ".wav";

        std::ofstream file(arquivo, std::ios::binary);
        if (!file.is_open()){
            RCLCPP_ERROR(this->get_logger(), "Erro ao abrir arquivo para gravação.");
            return;
        }

        CURL *curl = curl_easy_init();
        if (!curl) {
            RCLCPP_ERROR(this->get_logger(), "Falha ao inicializar CURL");
            return;
        }

        nlohmann::json dados;
        dados["texto"] = texto;

        std::string json_string = dados.dump();

        struct curl_slist *headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");

        curl_easy_setopt(curl, CURLOPT_URL, "http://localhost:8000/api_boca");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_string.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(json_string.size()));

        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, +[](void *ptr, size_t size, size_t nmemb, void *stream) -> size_t{
            std::ofstream *out = static_cast<std::ofstream*>(stream);
            size_t bytes = size * nmemb;

            out->write(reinterpret_cast<char*>(ptr), bytes);

            return out->good() ? bytes : 0;
        });

        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &file);

        CURLcode res = curl_easy_perform(curl);

        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);

        file.close();

        if (res != CURLE_OK) {
            RCLCPP_ERROR(this->get_logger(), "Erro na requisição CURL: %s", curl_easy_strerror(res));

        }else {
            std::string comando = "aplay \"" + arquivo + "\"";
            int resultado = std::system(comando.c_str());

            if (resultado != 0) {
                RCLCPP_ERROR(this->get_logger(), "Erro ao reproduzir áudio.");
            }
        }

        if (std::filesystem::exists(arquivo)) {
            std::filesystem::remove(arquivo);
        }

    }
};

int main(int argc, char *argv[]) {
    rclcpp::init(argc, argv);
    rclcpp::spin(std::make_shared<Boca_Node>());
    rclcpp::shutdown();
    return 0;
}
