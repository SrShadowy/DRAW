#pragma once

// Espera dos testes que dependem do laço de eventos (coop, sockets, timers).
//
// `QCoreApplication::processEvents(flags, ms)` volta na hora quando não há evento pendente, então
// um laço "while (!condição) processEvents(..., 5)" gira a 100% de CPU enquanto espera. Aqui o
// processamento BLOQUEIA até chegar um evento (socket, timer, postEvent) e um timer de `slice_ms`
// garante que a condição é conferida de novo mesmo sem evento (ex.: estado mudado por outra thread).

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>

namespace DrawTest {

inline void PumpEventsFor(int slice_ms) {
    QTimer wake;
    wake.setSingleShot(true);
    wake.start(slice_ms);
    // 1) Sem evento pendente, dorme até o próximo (o `wake` limita a espera a `slice_ms`).
    QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents);
    // 2) Drena as rodadas seguintes como o `processEvents(flags, ms)` antigo: um evento costuma
    //    gerar outros (socket lido -> mensagem -> resposta), e os testes contam com isso numa volta.
    QCoreApplication::processEvents(QEventLoop::AllEvents, slice_ms);
}

// Espera `condition` ficar verdadeira atendendo o laço de eventos; false se passar de `timeout_ms`.
template <typename Condition>
bool WaitFor(Condition&& condition, int timeout_ms, int slice_ms = 5) {
    QElapsedTimer waited;
    waited.start();
    while (!condition()) {
        if (waited.elapsed() > timeout_ms) {
            return false;
        }
        PumpEventsFor(slice_ms);
    }
    return true;
}

} // namespace DrawTest
