/*
 * Zero-IDF-patch wrapper for IDF v6.0 PSA AES-GCM on chips with SOC_AES_SUPPORT_GCM.
 * Eliminates per-packet malloc/free/zeroize of esp_gcm_context and skips the
 * dead software gcm_gen_table() rebuild when nonce_length == 12 (all DTLS 1.2).
 */
#include "sdkconfig.h"
#include "esp_idf_version.h"

#if (ESP_IDF_VERSION_MAJOR >= 6) && defined(CONFIG_SOC_AES_SUPPORT_GCM) && defined(CONFIG_MBEDTLS_HARDWARE_GCM) && defined(CONFIG_MBEDTLS_HARDWARE_AES)

#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "psa/crypto.h"
#include "soc/soc_memory_layout.h"
#include "hal/aes_hal.h"
#include "aes/esp_aes.h"

extern int esp_aes_process_dma_gcm(esp_aes_context *ctx, const unsigned char *input,
                                   unsigned char *output, size_t len,
                                   const unsigned char *aad, size_t aad_len);

extern void measure_start(const char *tag);
extern void measure_stop(const char *tag);

extern void esp_aes_acquire_hardware(void);
extern void esp_aes_release_hardware(void);

extern psa_status_t __real_esp_crypto_aes_gcm_encrypt(
    const psa_key_attributes_t *attributes,
    const uint8_t *key_buffer, size_t key_buffer_size,
    psa_algorithm_t alg,
    const uint8_t *nonce, size_t nonce_length,
    const uint8_t *additional_data, size_t additional_data_length,
    const uint8_t *plaintext, size_t plaintext_length,
    uint8_t *ciphertext, size_t ciphertext_size, size_t *ciphertext_length);

extern psa_status_t __real_esp_crypto_aes_gcm_decrypt(
    const psa_key_attributes_t *attributes,
    const uint8_t *key_buffer, size_t key_buffer_size,
    psa_algorithm_t alg,
    const uint8_t *nonce, size_t nonce_length,
    const uint8_t *additional_data, size_t additional_data_length,
    const uint8_t *ciphertext, size_t ciphertext_length,
    uint8_t *plaintext, size_t plaintext_size, size_t *plaintext_length);

static inline bool gcm_fast_ok(const psa_key_attributes_t *attributes,
                               size_t key_len, psa_algorithm_t alg,
                               size_t nonce_len, const uint8_t *aad, size_t aad_len,
                               const uint8_t *in, uint8_t *out, size_t len)
{
    if (!attributes || !in || !out || len == 0 || nonce_len != 12) {
        return false;
    }
    if (key_len != 16 && key_len != 32) {
        return false;
    }
    if (psa_get_key_type(attributes) != PSA_KEY_TYPE_AES) {
        return false;
    }
    if (PSA_ALG_AEAD_WITH_SHORTENED_TAG(alg, 0) != PSA_ALG_AEAD_WITH_SHORTENED_TAG(PSA_ALG_GCM, 0)) {
        return false;
    }
    if (PSA_ALG_AEAD_GET_TAG_LENGTH(alg) != 16) {
        return false;
    }
    if (aad_len > 4080 || (aad_len > 0 && (!aad || !esp_ptr_dma_capable(aad)))) {
        return false;
    }
    return esp_ptr_dma_capable(in) && esp_ptr_dma_capable(out);
}

static inline uint8_t ct_diff(const uint8_t *a, const uint8_t *b, size_t n)
{
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) {
        d |= (uint8_t)(a[i] ^ b[i]);
    }
    return d;
}

static int gcm_hw_oneshot(int mode,
                          const uint8_t *key, size_t key_len,
                          const uint8_t *nonce,
                          const uint8_t *aad, size_t aad_len,
                          const uint8_t *in, uint8_t *out, size_t len,
                          uint8_t tag[16])
{
    esp_aes_context aes_ctx;
    uint8_t j0[16];
    uint8_t h[16];

    measure_start("gcm_prep");
    aes_ctx.key_bytes = (uint8_t)key_len;
    memcpy(aes_ctx.key, key, key_len);
    memcpy(j0, nonce, 12);
    j0[12] = 0;
    j0[13] = 0;
    j0[14] = 0;
    j0[15] = 1;

    esp_aes_acquire_hardware();
    aes_ctx.key_in_hardware = aes_hal_setkey(aes_ctx.key, aes_ctx.key_bytes, mode);
    aes_hal_mode_init(ESP_AES_BLOCK_MODE_GCM);
    aes_hal_gcm_init((aad_len + 15) / 16, (8 * len) % 128);
    measure_stop("gcm_prep");

    measure_start("gcm_hash");
    aes_hal_gcm_calc_hash(h);
    measure_stop("gcm_hash");

    aes_hal_gcm_set_j0(j0);

    measure_start("gcm_dma");
    int ret = esp_aes_process_dma_gcm(&aes_ctx, in, out, len, aad, aad_len);
    measure_stop("gcm_dma");

    if (ret == 0) {
        aes_hal_gcm_read_tag(tag, 16);
    }
    esp_aes_release_hardware();
    return ret;
}

psa_status_t __wrap_esp_crypto_aes_gcm_encrypt(
    const psa_key_attributes_t *attributes,
    const uint8_t *key_buffer, size_t key_buffer_size,
    psa_algorithm_t alg,
    const uint8_t *nonce, size_t nonce_length,
    const uint8_t *additional_data, size_t additional_data_length,
    const uint8_t *plaintext, size_t plaintext_length,
    uint8_t *ciphertext, size_t ciphertext_size, size_t *ciphertext_length)
{
    if (!gcm_fast_ok(attributes, key_buffer_size, alg, nonce_length,
                     additional_data, additional_data_length,
                     plaintext, ciphertext, plaintext_length) ||
        ciphertext_size < plaintext_length + 16) {
        return __real_esp_crypto_aes_gcm_encrypt(
            attributes, key_buffer, key_buffer_size, alg,
            nonce, nonce_length, additional_data, additional_data_length,
            plaintext, plaintext_length, ciphertext, ciphertext_size, ciphertext_length);
    }
    uint8_t tag[16];
    int ret = gcm_hw_oneshot(ESP_AES_ENCRYPT, key_buffer, key_buffer_size, nonce,
                             additional_data, additional_data_length,
                             plaintext, ciphertext, plaintext_length, tag);
    if (ret != 0) {
        return PSA_ERROR_HARDWARE_FAILURE;
    }
    memcpy(ciphertext + plaintext_length, tag, 16);
    *ciphertext_length = plaintext_length + 16;
    return PSA_SUCCESS;
}

psa_status_t __wrap_esp_crypto_aes_gcm_decrypt(
    const psa_key_attributes_t *attributes,
    const uint8_t *key_buffer, size_t key_buffer_size,
    psa_algorithm_t alg,
    const uint8_t *nonce, size_t nonce_length,
    const uint8_t *additional_data, size_t additional_data_length,
    const uint8_t *ciphertext, size_t ciphertext_length,
    uint8_t *plaintext, size_t plaintext_size, size_t *plaintext_length)
{
    if (ciphertext_length < 16 || plaintext_size < ciphertext_length - 16 ||
        !gcm_fast_ok(attributes, key_buffer_size, alg, nonce_length,
                     additional_data, additional_data_length,
                     ciphertext, plaintext, ciphertext_length - 16)) {
        return __real_esp_crypto_aes_gcm_decrypt(
            attributes, key_buffer, key_buffer_size, alg,
            nonce, nonce_length, additional_data, additional_data_length,
            ciphertext, ciphertext_length, plaintext, plaintext_size, plaintext_length);
    }
    size_t payload_len = ciphertext_length - 16;
    uint8_t calc_tag[16];
    int ret = gcm_hw_oneshot(ESP_AES_DECRYPT, key_buffer, key_buffer_size, nonce,
                             additional_data, additional_data_length,
                             ciphertext, plaintext, payload_len, calc_tag);
    if (ret != 0) {
        memset(plaintext, 0, payload_len);
        return PSA_ERROR_HARDWARE_FAILURE;
    }
    if (ct_diff(calc_tag, ciphertext + payload_len, 16) != 0) {
        memset(plaintext, 0, payload_len);
        return PSA_ERROR_INVALID_SIGNATURE;
    }
    *plaintext_length = payload_len;
    return PSA_SUCCESS;
}

#endif /* SOC_AES_SUPPORT_GCM && MBEDTLS_HARDWARE_GCM && MBEDTLS_HARDWARE_AES */
