// Entrada 048: control de la tasa de video según lo que la red entrega de verdad.
//
// Hasta la 047 la tasa bajaba un 30 % cada vez que la ventana de cuadros en vuelo se llenaba en más de
// un tercio de las vueltas del bucle. Un visor lento (dibujar con HALFTONE costaba ~29 ms) o un solo
// cuadro grande alcanzaban para que la tasa cayera al mínimo y la resolución al 50 %: la imagen se veía
// pixelada incluso con los dos equipos en la misma red. Ahora se mide, con los acuses del técnico:
//   - el retardo de ida y vuelta de cada cuadro (envío -> acuse) y su mínimo reciente;
//   - lo que llegó de verdad (bytes confirmados por segundo).
// La tasa baja solo si crece la cola (retardo muy por encima del mínimo) y nunca por debajo de lo que la
// red ya está entregando; sube de a poco mientras no hay cola. Sin dependencias de Windows: se prueba
// en motor/tests/test_control.cpp.
#pragma once

#include <algorithm>
#include <cstdint>

namespace flujo {

constexpr uint32_t kCola = 64;            // cuadros recordados (múltiplo del máximo en vuelo)
constexpr uint32_t kColaAltaMs = 180;     // retardo por encima del mínimo que indica red saturada
constexpr uint32_t kColaBajaMs = 70;      // por debajo: hay lugar para subir
constexpr uint32_t kMinimoValidoMs = 10000;  // el mínimo se renueva cada 10 s (cambios de ruta)

class ControlTasa {
public:
    // elegida: la de Ajustes (tope). minima: piso absoluto.
    void iniciar(uint32_t elegida, uint32_t minima, uint32_t ahora) {
        *this = ControlTasa{};
        elegida_ = actual_ = elegida;
        minima_ = std::min(minima, elegida);
        evaluacion_ = minimoDesde_ = ahora;
    }

    void enviado(uint64_t secuencia, uint32_t ahora, uint32_t bytes) {
        envio_[secuencia % kCola] = ahora;
        bytes_[secuencia % kCola] = bytes;
        if (!hayEnvio_ || secuencia > ultimoEnviado_) ultimoEnviado_ = secuencia;
        hayEnvio_ = true;
    }

    // Acuse acumulativo: el técnico ya mostró «secuencia» (y lo anterior). llegada: cuándo llegó el acuse.
    void acuse(uint64_t secuencia, uint32_t llegada) {
        if (!hayEnvio_ || secuencia > ultimoEnviado_ || (hayAcuse_ && secuencia <= acuse_)) return;
        uint64_t desde = hayAcuse_ ? acuse_ + 1 : 0;
        if (secuencia + 1 > kCola) desde = std::max<uint64_t>(desde, secuencia + 1 - kCola);
        for (uint64_t s = desde; s <= secuencia; ++s) confirmados_ += bytes_[s % kCola];
        acuse_ = secuencia;
        hayAcuse_ = true;
        const uint32_t rtt = llegada - envio_[secuencia % kCola];
        if (rtt > 60000) return;  // reloj vuelto atrás o dato viejo
        sumaRtt_ += rtt;
        ++muestras_;
        if (rtt < minimoNuevo_) minimoNuevo_ = rtt;
        if (rtt < minimo_) minimo_ = rtt;
    }

    // Una vez por segundo. bloqueadoMs: cuánto del período el emisor quiso enviar y la ventana no lo dejó.
    // Devuelve la tasa nueva en kbps.
    uint32_t evaluar(uint32_t ahora, uint32_t bloqueadoMs) {
        const uint32_t periodo = std::max<uint32_t>(1, ahora - evaluacion_);
        const uint64_t entregado = confirmados_ * 8 / periodo;  // kbps
        const bool hayMinimo = minimo_ != UINT32_MAX;
        const uint32_t medio = muestras_ ? static_cast<uint32_t>(sumaRtt_ / muestras_) : 0;
        const uint32_t cola = hayMinimo && muestras_ ? (medio > minimo_ ? medio - minimo_ : 0) : 0;
        ultimaCola_ = cola;
        ultimoEntregado_ = static_cast<uint32_t>(std::min<uint64_t>(entregado, UINT32_MAX));
        const bool saturada = cola > kColaAltaMs || (bloqueadoMs > periodo / 2 && cola > kColaBajaMs);
        if (saturada) {
            // Bajar a lo que la red ya entrega (con margen) o un 15 %, lo que sea mayor: sin derrumbes.
            const uint32_t porEntrega = static_cast<uint32_t>(std::min<uint64_t>(entregado * 9 / 10, UINT32_MAX));
            actual_ = std::max({minima_, std::min(actual_, std::max(porEntrega, actual_ * 85 / 100))});
            libres_ = 0;
        } else if (cola < kColaBajaMs && ++libres_ >= 2 && actual_ < elegida_) {
            actual_ = std::min(elegida_, actual_ + std::max<uint32_t>(actual_ / 10, 250));
            libres_ = 0;
        }
        confirmados_ = 0;
        sumaRtt_ = 0;
        muestras_ = 0;
        evaluacion_ = ahora;
        if (ahora - minimoDesde_ >= kMinimoValidoMs) {
            // Renovar el mínimo (la ruta puede cambiar), pero de a poco: si no, una cola que dura más de 10 s
            // pasaría a parecer normal y la tasa volvería a subir sobre una red saturada.
            if (minimoNuevo_ != UINT32_MAX && minimo_ != UINT32_MAX) minimo_ = std::min(minimoNuevo_, minimo_ + 20);
            else if (minimoNuevo_ != UINT32_MAX) minimo_ = minimoNuevo_;
            minimoNuevo_ = UINT32_MAX;
            minimoDesde_ = ahora;
        }
        return actual_;
    }

    // Plazo para el cuadro más viejo sin acuse: el retardo propio de la ruta más un margen de cola.
    uint32_t plazoMs() const {
        const uint32_t base = minimo_ == UINT32_MAX ? 0 : minimo_;
        return std::clamp<uint32_t>(base + 220, 220, 900);
    }

    uint32_t actual() const { return actual_; }
    uint32_t minimo() const { return minimo_ == UINT32_MAX ? 0 : minimo_; }
    uint32_t cola() const { return ultimaCola_; }
    uint32_t entregado() const { return ultimoEntregado_; }

private:
    uint32_t envio_[kCola] = {};
    uint32_t bytes_[kCola] = {};
    uint64_t ultimoEnviado_ = 0, acuse_ = 0;
    bool hayEnvio_ = false, hayAcuse_ = false;
    uint64_t confirmados_ = 0, sumaRtt_ = 0;
    uint32_t muestras_ = 0;
    uint32_t minimo_ = UINT32_MAX, minimoNuevo_ = UINT32_MAX, minimoDesde_ = 0;
    uint32_t elegida_ = 0, actual_ = 0, minima_ = 0, libres_ = 0, evaluacion_ = 0;
    uint32_t ultimaCola_ = 0, ultimoEntregado_ = 0;
};

}  // namespace flujo
