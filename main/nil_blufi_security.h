// main/nil_blufi_security.h - BLUFI key negotiation (DH) and AES-CFB for Wi-Fi setup.
#pragma once

#include <stdbool.h>
#include <stdint.h>

void nil_blufi_negotiate(uint8_t *data, int len, uint8_t **output_data,
                         int *output_len, bool *need_free);
int nil_blufi_encrypt(uint8_t iv8, uint8_t *data, int len);
int nil_blufi_decrypt(uint8_t iv8, uint8_t *data, int len);
uint16_t nil_blufi_checksum(uint8_t iv8, uint8_t *data, int len);
int nil_blufi_security_init(void);
void nil_blufi_security_deinit(void);
