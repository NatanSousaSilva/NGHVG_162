#ifndef FUNCOESAUXILIARES_HPP
#define FUNCOESAUXILIARES_HPP

#include <array>
#include <atomic>
#include <cstddef>
#include <vector>
#include <algorithm>

template<typename tipo, size_t capacidade>
class Buffer_SPSC {
    static_assert(capacidade > 0, "Capacidade deve ser maior que zero");

private:
    std::array<tipo, capacidade> buffer_;

    std::atomic<size_t> head_{0};
    std::atomic<size_t> tail_{0};

public:
    bool push(const tipo& valor) {
        size_t head = head_.load(std::memory_order_relaxed);
        size_t tail = tail_.load(std::memory_order_acquire);

        if (head - tail >= capacidade) return false;

        buffer_[head % capacidade] = valor;
        head_.store(head + 1, std::memory_order_release);

        return true;
    }

    bool push(const tipo* dados, size_t quantidade) {
        if (quantidade > capacidade) return false;

        size_t head = head_.load(std::memory_order_relaxed);
        size_t tail = tail_.load(std::memory_order_acquire);

        if (head - tail + quantidade > capacidade) return false;

        for (size_t i = 0; i < quantidade; ++i) {
            buffer_[(head + i) % capacidade] = dados[i];
        }

        head_.store(head + quantidade, std::memory_order_release);

        return true;
    }

    bool pop(tipo& valor) {
        size_t tail = tail_.load(std::memory_order_relaxed);
        size_t head = head_.load(std::memory_order_acquire);

        if (head == tail) return false;

        valor = buffer_[tail % capacidade];
        tail_.store(tail + 1, std::memory_order_release);

        return true;
    }

    bool pop(std::vector<tipo>& saida, size_t quantidade) {
        if (quantidade > capacidade) return false;

        size_t tail = tail_.load(std::memory_order_relaxed);
        size_t head = head_.load(std::memory_order_acquire);

        if (head - tail < quantidade) return false;

        saida.resize(quantidade);

        for (size_t i = 0; i < quantidade; ++i) {
            saida[i] = buffer_[(tail + i) % capacidade];
        }

        tail_.store(tail + quantidade, std::memory_order_release);

        return true;
    }

    size_t size() const {
        size_t head = head_.load(std::memory_order_acquire);
        size_t tail = tail_.load(std::memory_order_acquire);

        return head - tail;
    }

    bool empty() const { return size() == 0; }
    bool full() const { return size() >= capacidade; }
};

#endif
