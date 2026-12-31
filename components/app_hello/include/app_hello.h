#pragma once
#include "esp_gsp.h"

/* Start once from the composition root. The borrowed scene lives until shutdown. */
typedef struct app_hello *app_hello_handle_t;
esp_gsp_err_t app_hello_create(esp_gsp_handle_t ui, app_hello_handle_t *out);
/* Host only. The dispatcher must have stopped polling before destruction. */
esp_gsp_err_t app_hello_destroy(app_hello_handle_t *out);
