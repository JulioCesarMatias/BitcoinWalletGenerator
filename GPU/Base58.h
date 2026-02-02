#pragma once

#include <stdint.h>
#include <stdio.h>

#define SIZE_HASH160 20        // Each Hash160 is 20 bytes
#define SIZE_PRIV_KEY 32 	   // Length of the private key that is generated from input seed (in bytes)

// Função para codificação Base58
// Retorna o tamanho da string codificada (incluindo o nulo terminador) ou 0 em caso de erro.
__device__ static inline size_t base58_encode(const uint8_t *data, char *output, size_t output_len) {
    // 1. Contar zeros iniciais
    size_t zeros = 0;
    while (zeros < SIZE_PRIV_KEY + 2 + 4 && data[zeros] == 0) {
        zeros++;
    }

    // 2. Usar buffer estático para o número grande (big-endian)
    // O tamanho máximo da string Base58 é aproximadamente 138% do tamanho dos dados de entrada.
    // Para WIF (37 bytes), o tamanho máximo é 52. Usaremos 60 para segurança.
    // O buffer b58 precisa ser grande o suficiente para o número grande.
    // O tamanho máximo de entrada é 38 bytes (WIF + checksum).
    // 38 * log(256)/log(58) ~= 51.9. Usaremos 60.
    uint8_t b58[60] = {0};
    size_t b58_size = 60;

    // 3. Conversão de base 256 para base 58
    for (size_t i = 0; i < SIZE_PRIV_KEY + 2 + 4; i++) {
        int carry = data[i];
        for (size_t j = b58_size - 1; j > 0; j--) {
            carry = carry + 256 * b58[j];
            b58[j] = carry % 58;
            carry = carry / 58;
        }
        b58[0] = carry; // O carry restante vai para o primeiro dígito
    }

    // 4. Encontrar o primeiro dígito Base58 não-zero
    size_t first_digit = 0;
    while (first_digit < b58_size && b58[first_digit] == 0) {
        first_digit++;
    }

    // 5. Construir a string de saída
    size_t encoded_len = zeros + (b58_size - first_digit);
    if (encoded_len + 1 > output_len) {
        return 0; // Buffer de saída muito pequeno
    }

    static const char *BASE58_ALPHABET = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";

    // Adicionar os '1's iniciais (zeros)
    for (size_t i = 0; i < zeros; i++) {
        output[i] = BASE58_ALPHABET[0];
    }

    // Adicionar os dígitos Base58
    for (size_t i = first_digit; i < b58_size; i++) {
        output[zeros + (i - first_digit)] = BASE58_ALPHABET[b58[i]];
    }

    output[encoded_len] = '\0';

    return encoded_len + 1;
}

static inline uint8_t* base58_to_hash160(const char* input) {

    int slen = strlen(input);

    // Número máximo: log256/log58 ≈ 1.365
    int bin_sz = (int)(slen * 1.5) + 5;

    uint8_t* bin = (uint8_t*)calloc(bin_sz, 1);
    int bin_len = 1;

    static const char *BASE58_ALPHABET = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";

    for (int i = 0; i < slen; i++) {
        const char* ch = strchr(BASE58_ALPHABET, input[i]);
        if (!ch) {
            printf("Caractere inválido no endereço Base58!\n");
            free(bin);
            return NULL;
        }

        int carry = ch - BASE58_ALPHABET;

        for (int j = 0; j < bin_len; j++) {
            carry += bin[j] * 58;
            bin[j] = carry & 0xFF;
            carry >>= 8;
        }

        while (carry > 0) {
            if (bin_len >= bin_sz) {
                free(bin);
                printf("Buffer insuficiente.\n");
                return NULL;
            }
            bin[bin_len++] = carry & 0xFF;
            carry >>= 8;
        }
    }

    // conta zeros (1 → 0x00)
    int zeros = 0;
    while (zeros < slen && input[zeros] == '1')
        zeros++;

    // constrói payload final
    int decoded_len = zeros + bin_len;

    if (decoded_len < 25) {
        printf("Endereço Base58 inválido!\n");
        free(bin);
        return NULL;
    }

    uint8_t* decoded = (uint8_t*)malloc(decoded_len);
    memset(decoded, 0, zeros);
    for (int i = 0; i < bin_len; i++) {
        decoded[zeros + i] = bin[bin_len - 1 - i];
    }

    free(bin);

    // extrai HASH160 (20 bytes)
    uint8_t* hash160 = (uint8_t*)malloc(20);
    memcpy(hash160, decoded + 1, 20);

    printf("Target Address: %s Target Address Hash: ", input);
    for (int i = 0; i < 20; i++) {
        printf("%02x", hash160[i]);
    }
    printf("\n");

    free(decoded);

    return hash160;
}