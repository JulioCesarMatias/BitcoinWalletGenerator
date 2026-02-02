#ifndef GPUSECP
#define GPUSECP

#include <vector>
#include <stdint.h>
#include <stdio.h>
#include <curand.h>
#include <curand_kernel.h>

#define THREADS_PER_BLOCK 256

#define NUM_GTABLE_CHUNK 16    // Number of GTable chunks that are pre-computed and stored in global memory
#define NUM_GTABLE_VALUE 65536 // Number of GTable values per chunk (all possible states) (2 ^ NUM_GTABLE_CHUNK)
#define SIZE_GTABLE_POINT 32   // Each Point in GTable consists of two 32-byte coordinates (X and Y)
#define COUNT_GTABLE_POINTS (NUM_GTABLE_CHUNK * NUM_GTABLE_VALUE)

#define SECONDS_TO_MILLISECONDS(x) (x * 1000)
#define SIZE_HASH160 20        // Each Hash160 is 20 bytes
#define SIZE_PRIV_KEY 32 	   // Length of the private key that is generated from input seed (in bytes)

//Contains the first element index for each chunk
//Pre-computed to save one multiplication
__constant__ int CHUNK_FIRST_ELEMENT[NUM_GTABLE_CHUNK] = {
  65536*0,  65536*1,  65536*2,  65536*3,
  65536*4,  65536*5,  65536*6,  65536*7,
  65536*8,  65536*9,  65536*10, 65536*11,
  65536*12, 65536*13, 65536*14, 65536*15,
};

#define CudaSafeCall(err) __cudaSafeCall(err, __FILE__, __LINE__)

class GPUSecp
{

public:
	GPUSecp(const uint8_t *gTableXCPU, const uint8_t *gTableYCPU);

	void doIterationSecp256k1Sequential(uint8_t *_startKey, uint8_t *_targetHash160Compressed, uint64_t _iteration, uint8_t *_actualKey, char *_wifCompressed, char *_privKeyHexadecimalInverted, bool *_stopGeneration);
	void doFreeMemory(void);

private:
	// GTable buffer containing ~1 million pre-computed points for Secp256k1 point multiplication
	uint8_t *gTableXGPU;
	uint8_t *gTableYGPU;

	uint32_t numThreadsGPU;
};

#endif // GPUSecpH
