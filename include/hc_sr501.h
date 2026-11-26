#ifndef HC_SR501_H
#define HC_SR501_H

#include <stdbool.h>

void hc_sr501_init(void);
bool hc_sr501_detected(void);

bool hc_sr501_is_initialized(void);

#endif