/**
 * @file mdns_service.h
 * @brief mDNS service for SenseCore (sensecore.local)
 */

#ifndef MDNS_SERVICE_H
#define MDNS_SERVICE_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize mDNS with hostname "sensecore" and HTTP service
 *
 * After calling this, the device is reachable at http://sensecore.local
 */
esp_err_t mdns_service_init(void);

#ifdef __cplusplus
}
#endif

#endif /* MDNS_SERVICE_H */
