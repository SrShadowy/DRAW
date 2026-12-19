#include "document_transaction.hpp"

// DocumentTransaction: o aviso "vou alterar este documento". Separado de document_transaction.cpp
// (teto G5).

namespace Draw {

namespace {

DocumentTransaction::BeforeMutationHook g_before_mutation = nullptr;

} // namespace

void DocumentTransaction::SetBeforeMutationHook(BeforeMutationHook hook) noexcept {
    g_before_mutation = hook;
}

void DocumentTransaction::NotifyBeforeMutation(Canvas& canvas) {
    if (g_before_mutation) {
        g_before_mutation(canvas);
    }
}

} // namespace Draw
