/*
 * SPDX-FileCopyrightText: 2025 Espressif Systems (Shanghai) CO., LTD
 * SPDX-License-Identifier: LicenseRef-Espressif-Modified-MIT
 *
 * See LICENSE file for details.
 */

#include "media_lib_os.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/**
 * @brief  This file provide weak realization of MOCK media_lib API
 *         So that it can run without media_lib
 */

#define WEAK __attribute__((weak))

// Mock memory allocation functions
void* WEAK media_lib_malloc(size_t size)
{
    return malloc(size);
}

void* WEAK media_lib_calloc(size_t nmemb, size_t size)
{
    return calloc(nmemb, size);
}

void* WEAK media_lib_realloc(void *ptr, size_t size)
{
    return realloc(ptr, size);
}

void WEAK media_lib_free(void *ptr) {
    free(ptr);
}

int WEAK media_lib_mutex_create(media_lib_mutex_handle_t *mutex)
{
    if (mutex == NULL) {
        return -1;
    }
    *mutex = (media_lib_mutex_handle_t)xSemaphoreCreateRecursiveMutex();
    return (*mutex ? 0 : -1);
}

int WEAK media_lib_mutex_destroy(media_lib_mutex_handle_t mutex)
{
    if (mutex == NULL) {
        return -1;
    }
    vSemaphoreDelete((QueueHandle_t)mutex);
    return 0;
}

int WEAK media_lib_mutex_lock(media_lib_mutex_handle_t mutex, uint32_t timeout)
{
    if (mutex == NULL) {
        return -1;
    }
    if (timeout != 0xFFFFFFFF) {
        timeout = pdMS_TO_TICKS(timeout);
    }
    return xSemaphoreTakeRecursive(mutex, timeout) == pdTRUE ? 0 : -1;
}

int WEAK media_lib_mutex_unlock(media_lib_mutex_handle_t mutex) {
    if (mutex == NULL) {
        return -1;
    }
    return xSemaphoreGiveRecursive((SemaphoreHandle_t)mutex) == pdTRUE ? 0 : -1;
}

int WEAK media_lib_sema_create(media_lib_sema_handle_t *sema)
{
    if (!sema) return -1;
    *sema = xSemaphoreCreateBinary();
    return *sema ? 0 : -1;
}

int WEAK media_lib_sema_lock(media_lib_sema_handle_t sema, uint32_t timeout)
{
    TickType_t ticks = timeout == MEDIA_LIB_MAX_LOCK_TIME ? portMAX_DELAY : pdMS_TO_TICKS(timeout);
    return sema && xSemaphoreTake((SemaphoreHandle_t)sema, ticks) == pdTRUE ? 0 : -1;
}

int WEAK media_lib_sema_unlock(media_lib_sema_handle_t sema)
{
    return sema && xSemaphoreGive((SemaphoreHandle_t)sema) == pdTRUE ? 0 : -1;
}

int WEAK media_lib_sema_destroy(media_lib_sema_handle_t sema)
{
    if (!sema) return -1;
    vSemaphoreDelete((SemaphoreHandle_t)sema);
    return 0;
}

void WEAK media_lib_thread_sleep(int ms)
{
   vTaskDelay(pdMS_TO_TICKS(ms));
}
