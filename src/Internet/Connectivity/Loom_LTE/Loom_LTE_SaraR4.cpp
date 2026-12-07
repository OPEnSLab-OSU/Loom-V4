#include <TinyGsmClientSaraR4.h>

#include "Loom_LTE_TinyGsmAdapter.h"

Loom_LTE_Modem *createSaraR4LteModem(Stream &stream) {
    return new Loom_LTE_TinyGsmAdapter<TinyGsmSaraR4, TinyGsmSaraR4::GsmClientSaraR4>(stream);
}
