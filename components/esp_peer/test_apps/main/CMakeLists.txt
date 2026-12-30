idf_component_register(SRCS "main.c" "network.c" "peer_ut.c" "stress_sctp.c" "dtls_gcm_fast.c"
                       INCLUDE_DIRS ".")

idf_build_get_property(idf_ver_major IDF_VERSION_MAJOR)
if(idf_ver_major GREATER_EQUAL 6 AND CONFIG_SOC_AES_SUPPORT_GCM AND CONFIG_MBEDTLS_HARDWARE_GCM AND CONFIG_MBEDTLS_HARDWARE_AES)
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,-u,__wrap_esp_crypto_aes_gcm_encrypt"
        "-Wl,-u,__wrap_esp_crypto_aes_gcm_decrypt"
        "-Wl,--wrap=esp_crypto_aes_gcm_encrypt"
        "-Wl,--wrap=esp_crypto_aes_gcm_decrypt"
    )
endif()
