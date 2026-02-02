#include "GPUSecp.h"
#include <cuda.h>
#include <cuda_runtime.h>
#include <device_launch_parameters.h>
#include "GPUMath.h"
#include "GPUHash.h"
#include "Base58.h"

__device__ bool stopGeneration = false;
__device__ uint8_t targetHash160Compressed[SIZE_HASH160];
__device__ uint8_t startKey[SIZE_PRIV_KEY];
__device__ uint8_t actualKey[SIZE_PRIV_KEY];
__device__ char wifCompressed[2 * SIZE_PRIV_KEY];
__device__ char privKeyHexadecimalInverted[2 * SIZE_PRIV_KEY + 1];

inline void __cudaSafeCall(cudaError err, const char *file, const int line) {
  if (cudaSuccess != err) {
    fprintf(stderr, "cudaSafeCall() failed at %s:%i : %s\n", file, line, cudaGetErrorString(err));
    exit(-1);
  }
}

GPUSecp::GPUSecp(const uint8_t *gTableXCPU,const uint8_t *gTableYCPU) {
    int gpuId = 0;

    CudaSafeCall(cudaSetDevice(gpuId));

    cudaDeviceProp deviceProp;
    CudaSafeCall(cudaGetDeviceProperties(&deviceProp, gpuId));

	this->numThreadsGPU = deviceProp.multiProcessorCount;

    fprintf(stderr, "GPU #%d %s %.1fMB Grid %dx%d\n", gpuId, deviceProp.name, (double)deviceProp.totalGlobalMem / 1048576.0, this->numThreadsGPU, THREADS_PER_BLOCK);

    CudaSafeCall(cudaMalloc((void **)&gTableXGPU, COUNT_GTABLE_POINTS * SIZE_GTABLE_POINT));
    CudaSafeCall(cudaMemset(gTableXGPU, 0, COUNT_GTABLE_POINTS * SIZE_GTABLE_POINT));
    CudaSafeCall(cudaMemcpy(gTableXGPU, gTableXCPU, COUNT_GTABLE_POINTS * SIZE_GTABLE_POINT, cudaMemcpyHostToDevice));

    CudaSafeCall(cudaMalloc((void **)&gTableYGPU, COUNT_GTABLE_POINTS * SIZE_GTABLE_POINT));
    CudaSafeCall(cudaMemset(gTableYGPU, 0, COUNT_GTABLE_POINTS * SIZE_GTABLE_POINT));
    CudaSafeCall(cudaMemcpy(gTableYGPU, gTableYCPU, COUNT_GTABLE_POINTS * SIZE_GTABLE_POINT, cudaMemcpyHostToDevice));

    CudaSafeCall(cudaGetLastError());
}

//Cuda Secp256k1 Point Multiplication
//Takes 32-byte privKey + gTable and outputs 64-byte public key [qx,qy]
__device__ void _PointMultiSecp256k1(uint64_t *qx, uint64_t *qy, uint16_t *privKey, uint8_t *gTableX, uint8_t *gTableY) {
    int chunk = 0;
    uint64_t qz[5] = {1, 0, 0, 0, 0};

    //Find the first non-zero point [qx,qy]
    for (; chunk < NUM_GTABLE_CHUNK; chunk++) {
      if (privKey[chunk] > 0) {
        int index = (CHUNK_FIRST_ELEMENT[chunk] + (privKey[chunk] - 1)) * SIZE_GTABLE_POINT;
        memcpy(qx, gTableX + index, SIZE_GTABLE_POINT);
        memcpy(qy, gTableY + index, SIZE_GTABLE_POINT);
        chunk++;
        break;
      }
    }

    //Add the remaining chunks together
    for (; chunk < NUM_GTABLE_CHUNK; chunk++) {
      if (privKey[chunk] > 0) {
        uint64_t gx[4];
        uint64_t gy[4];

        int index = (CHUNK_FIRST_ELEMENT[chunk] + (privKey[chunk] - 1)) * SIZE_GTABLE_POINT;
        
        memcpy(gx, gTableX + index, SIZE_GTABLE_POINT);
        memcpy(gy, gTableY + index, SIZE_GTABLE_POINT);

        _PointAddSecp256k1(qx, qy, qz, gx, gy);
      }
    }

    // Performing modular inverse on qz to obtain the public key [qx,qy]
    _ModInv(qz);
    _ModMult(qx, qz);
    _ModMult(qy, qz);
}

// Função principal de conversão. Retorna true em caso de sucesso, false em caso de falha.
// O resultado WIF é escrito no buffer wif_output.
__device__ bool convertHexadecimalToWIFCompressed(char *privKey, char *wif_output, size_t output_len) {
    uint8_t private_key_bytes[SIZE_PRIV_KEY];
    uint8_t extended_key[SIZE_PRIV_KEY + 2];
    
    // Converte o privKey em hexadecimal para bytes
    for (size_t i = 0; i < SIZE_PRIV_KEY; i++) {
        // Converte caractere alto
        char c_high = privKey[i * 2];
        uint8_t high = (c_high >= '0' && c_high <= '9') ? (c_high - '0') :
                       (c_high >= 'a' && c_high <= 'f') ? (c_high - 'a' + 10) :
                       (c_high >= 'A' && c_high <= 'F') ? (c_high - 'A' + 10) :
                       0xFF;

        // Converte caractere baixo
        char c_low = privKey[i * 2 + 1];
        uint8_t low = (c_low >= '0' && c_low <= '9') ? (c_low - '0') :
                      (c_low >= 'a' && c_low <= 'f') ? (c_low - 'a' + 10) :
                      (c_low >= 'A' && c_low <= 'F') ? (c_low - 'A' + 10) :
                      0xFF;

        // Validação
        if (high == 0xFF || low == 0xFF) {
            printf("Erro: Chave privada hexadecimal inválida.");
            return false; // caractere inválido
        }

        private_key_bytes[i] = (high << 4) | low;
    }

    // Chave estendida: Prefixo + Chave Privada + Sufixo
    extended_key[0] = 0x80;
    memcpy(extended_key + 1, private_key_bytes, SIZE_PRIV_KEY);
    extended_key[(SIZE_PRIV_KEY + 2) - 1] = 0x01;

    uint8_t hash1[32];
    uint8_t hash2[32];
    // O tamanho máximo da chave estendida WIF é 34 bytes (1 prefixo + 32 chave + 1 sufixo).
    // O array extended_data precisa de 34 + 4 (checksum) = 38 bytes.
    uint8_t extended_data[38];

    // Double SHA-256
    sha256(extended_key, SIZE_PRIV_KEY + 2, hash1);
    sha256(hash1, 32, hash2);

    // Concatenar dados e checksum (primeiros 4 bytes de hash2)
    memcpy(extended_data, extended_key, SIZE_PRIV_KEY + 2);
    memcpy(extended_data + SIZE_PRIV_KEY + 2, hash2, 4);

    // O tamanho total dos dados a serem codificados é data_len + 4
    size_t len = base58_encode(extended_data, wif_output, output_len);

    if (len > 0) {
        return true;
    }

    return false; // Erro: Falha na codificação Base58Check.
}

__device__ size_t convertBytesToHex(const uint8_t *byte_array, size_t byte_len, char *hex_string, size_t hex_string_len) {
    const char *hex_chars = "0123456789abcdef";

    // Verifica se há espaço suficiente: 2 chars por byte + terminador nulo
    if (hex_string_len < 2 * byte_len + 1) {
        return 0; 
    }

    for (size_t i = 0; i < byte_len; i++) {
        uint8_t b = byte_array[i];
        hex_string[i * 2]     = hex_chars[(b >> 4) & 0x0F];  // nibble alto
        hex_string[i * 2 + 1] = hex_chars[b & 0x0F];         // nibble baixo
    }

    hex_string[2 * byte_len] = '\0'; // terminador nulo

    return 2 * byte_len;
}

__device__ __host__ void reverseHexadecimal(const char *input, char *output) {
    // Compute string length manually (device-safe)
    int len = 0;
    while (input[len] != '\0') len++;

    // Each byte = 2 hex chars
    if (len % 2 != 0) {
        output[0] = '\0';
        return;
    }

    // Reverse bytes (2 hex chars per byte)
    for (int i = 0; i < len; i += 2) {
        output[i]     = input[len - i - 2];
        output[i + 1] = input[len - i - 1];
    }

    output[len] = '\0'; // Null-terminate
}

// Incrementa um número grande em bytes (little endian)
__device__ void add_big_uint(uint8_t *num, uint64_t addend) {
    uint64_t carry = addend;
    for (int i = 0; i < SIZE_PRIV_KEY && carry > 0; i++) {
        uint64_t val = (uint64_t)num[i] + (carry & 0xFF);
        num[i] = val & 0xFF;
        carry = (carry >> 8) + (val >> 8);
    }
}

__device__ __forceinline__ bool compare_hash160(const uint8_t *h, const uint8_t *t) {
    #pragma unroll
    for (int i = 0; i < SIZE_HASH160; i++) {
        if (h[i] != t[i]) return false;
    }
    return true;
}

//GPU kernel function for computing Secp256k1 public key from sequential keys
__global__ void CudaRunSecp256k1Sequential(uint64_t iteration, uint8_t *gTableXGPU, uint8_t *gTableYGPU, uint32_t _numThreadsGPU) {
    uint8_t keyIndex[SIZE_PRIV_KEY];

    for (int i = 0; i < SIZE_PRIV_KEY; i++) {
        keyIndex[i] = startKey[i];
    }

    uint64_t totalCudaThreads = _numThreadsGPU * THREADS_PER_BLOCK;
    uint64_t totalKeysPerIteration = totalCudaThreads * 1000;
  
    uint64_t offset = iteration * totalKeysPerIteration;

    add_big_uint(keyIndex, offset);
    add_big_uint(keyIndex, ((blockIdx.x * blockDim.x) + threadIdx.x));
   
    for (int64_t i = 0; i < (totalKeysPerIteration / totalCudaThreads); i++) {
        uint64_t qx[4];
        uint64_t qy[4];
        uint8_t hash160Compressed[SIZE_HASH160];

        _PointMultiSecp256k1(qx, qy, (uint16_t *)keyIndex, gTableXGPU, gTableYGPU);

        _GetHash160Compressed(qx, (uint8_t)(qy[0] & 1), hash160Compressed);

        // Comparação e Sinalização
        if (compare_hash160(hash160Compressed, targetHash160Compressed)) {
            char privKeyInHexadecimal[2 * SIZE_PRIV_KEY + 1];
 
            convertBytesToHex(keyIndex, SIZE_PRIV_KEY, privKeyInHexadecimal, sizeof(privKeyInHexadecimal));

            reverseHexadecimal(privKeyInHexadecimal, privKeyHexadecimalInverted);

            if (convertHexadecimalToWIFCompressed(privKeyHexadecimalInverted, wifCompressed, sizeof(wifCompressed))) {
                stopGeneration = true;
              } else {
               printf("Erro na conversão WIF.\n");
            }
        }
        add_big_uint(keyIndex, totalCudaThreads);
    }
    for (int i = 0; i < SIZE_PRIV_KEY; i++) {
        actualKey[i] = keyIndex[i];
    }
}

void GPUSecp::doIterationSecp256k1Sequential(uint8_t *_startKey, uint8_t *_targetHash160Compressed, uint64_t _iteration, uint8_t *_actualKey, char *_wifCompressed, char *_privKeyHexadecimalInverted, bool *_stopGeneration) {
    // Passagem de valores de Host para CUDA
    cudaMemcpyToSymbol(targetHash160Compressed, _targetHash160Compressed, SIZE_HASH160);
    cudaMemcpyToSymbol(startKey, _startKey, SIZE_PRIV_KEY);
    
    // Kernel
    CudaRunSecp256k1Sequential<<<this->numThreadsGPU, THREADS_PER_BLOCK>>>(_iteration, gTableXGPU, gTableYGPU, this->numThreadsGPU);

    // Passagem de valores de CUDA para Host
    cudaMemcpyFromSymbol(_stopGeneration, stopGeneration, sizeof(bool), 0, cudaMemcpyDeviceToHost);
    cudaMemcpyFromSymbol(_actualKey, actualKey, SIZE_PRIV_KEY, 0, cudaMemcpyDeviceToHost);
    cudaMemcpyFromSymbol(_wifCompressed, wifCompressed, 2 * SIZE_PRIV_KEY, 0, cudaMemcpyDeviceToHost);
    cudaMemcpyFromSymbol(_privKeyHexadecimalInverted, privKeyHexadecimalInverted, 2 * SIZE_PRIV_KEY + 1, 0, cudaMemcpyDeviceToHost);

    // Busca por erros de execução em CUDA
    CudaSafeCall(cudaGetLastError());
}

void GPUSecp::doFreeMemory(void) {
    CudaSafeCall(cudaFree(gTableXGPU));
    CudaSafeCall(cudaFree(gTableYGPU));
}