#include <cstring>
#include <cmath>
#include <algorithm>
#include <iterator>
#include <iostream>
#include <cassert>
#include <iomanip>
#include <fstream>
#include "GPU/GPUSecp.h"
#include "CPU/SECP256k1.h"
#include <sys/resource.h>
#include <chrono>
#include <time.h>
#include "GPU/Base58.h"

// Ponto inicial da geração de carteiras
#define INITIAL_NUMBER "1625804966578372631578"

// Carteira alvo que queremos encontrar
#define TARGET_ADDRESS "1PWo3JeB9jrGwfHDNpdGK54CRas7fsVzXU"

void loadGTable(uint8_t *gTableX, uint8_t *gTableY) {
	Secp256K1 *secp = new Secp256K1();
	secp->Init();

	for (int i = 0; i < NUM_GTABLE_CHUNK; i++)
	{
		for (int j = 0; j < NUM_GTABLE_VALUE - 1; j++)
		{
			int element = (i * NUM_GTABLE_VALUE) + j;
			Point p = secp->GTable[element];
			for (int b = 0; b < 32; b++) {
				gTableX[(element * SIZE_GTABLE_POINT) + b] = p.x.GetByte64(b);
				gTableY[(element * SIZE_GTABLE_POINT) + b] = p.y.GetByte64(b);
			}
		}
	}
}

// Converte uma string decimal (ex: "20112871792") em um array de bytes little endian (até 256 bits)
void decimalToPrivKey(const char *decimalStr, uint8_t privKey[SIZE_PRIV_KEY]) {
    // Zera o array
    for (int i = 0; i < SIZE_PRIV_KEY; i++) {
        privKey[i] = 0;
    }

    // Vetor temporário em base 10 (cada elemento é um dígito decimal)
    int digits[80] = {0};
    int numDigits = 0;

    // Valida e carrega os dígitos (de trás pra frente)
    for (int i = strlen(decimalStr) - 1; i >= 0; i--) {
        if (!isdigit((unsigned char)decimalStr[i])) {
            printf("Erro: caractere inválido '%c' na entrada.\n", decimalStr[i]);
            return;
        }
        digits[numDigits++] = decimalStr[i] - '0';
    }

    // Converte de base 10 → base 256 (divisão repetida por 256)
    int byteIndex = 0;
    while (numDigits > 0 && byteIndex < SIZE_PRIV_KEY) {
        int carry = 0;
        for (int i = numDigits - 1; i >= 0; i--) {
            int cur = digits[i] + carry * 10;
            digits[i] = cur / 256;
            carry = cur % 256;
        }
        privKey[byteIndex++] = (uint8_t)carry;

        // Remove zeros à esquerda no vetor de dígitos
        while (numDigits > 0 && digits[numDigits - 1] == 0)
            numDigits--;
    }
}

// Converte um número grande (array de bytes little-endian) em string decimal
std::string bigToDecimal(const uint8_t *bytes) {
    std::vector<int> digits(1, 0); // número em base 10 (cada posição = 1 dígito decimal)

    // percorre do byte mais significativo ao menos significativo
    for (int i = SIZE_PRIV_KEY - 1; i >= 0; i--) {
        int carry = bytes[i];
        for (size_t j = 0; j < digits.size(); j++) {
            int val = digits[j] * 256 + carry;
            digits[j] = val % 10;
            carry = val / 10;
        }
        while (carry > 0) {
            digits.push_back(carry % 10);
            carry /= 10;
        }
    }

    // converte vetor de dígitos para string
    std::string result;
    for (int i = digits.size() - 1; i >= 0; i--) {
        result += '0' + digits[i];
    }

    return result;
}

std::string divideBigIntByUint64(std::string bigDecimal, uint64_t divisor) {
    if (divisor == 0) {
        return "0";
    }

    std::string result;
    uint64_t remainder = 0;

    for (char c : bigDecimal) {
        if (c < '0' || c > '9') continue;
        uint64_t current = remainder * 10 + (c - '0');
        result.push_back((current / divisor) + '0');
        remainder = current % divisor;
    }

    // remover zeros à esquerda
    size_t pos = result.find_first_not_of('0');
    if (pos != std::string::npos)
        result = result.substr(pos);
    else
        result = "0";

    return result;
}

std::string subtractBigDecimal(std::string a, uint8_t b[SIZE_PRIV_KEY]) {
    // A função bigToDecimal é um placeholder, mas é necessária para converter o array uint8_t[]
    // para a string decimal que a lógica de subtração espera.
    // Assumindo que a função bigToDecimal(uint8_t*, int) está implementada e funciona.
    std::string b_str = bigToDecimal(b);

    // igualar tamanhos adicionando zeros à esquerda
    while (a.size() < b_str.size()) a.insert(a.begin(), '0');
    while (b_str.size() < a.size()) b_str.insert(b_str.begin(), '0');

    std::string result;
    int borrow = 0;

    for (int i = a.size() - 1; i >= 0; i--) {
        int digitA = a[i] - '0' - borrow;
        int digitB = b_str[i] - '0';
        if (digitA < digitB) {
            digitA += 10;
            borrow = 1;
        } else {
            borrow = 0;
        }
        result.push_back((digitA - digitB) + '0');
    }

    // remover zeros à esquerda
    while (result.size() > 1 && result.back() == '0')
        result.pop_back();

    std::reverse(result.begin(), result.end());
    return result;
}

std::string formatNumber(const std::string& num) {
    std::string result;
    int count = 0;

    // percorre da direita pra esquerda
    for (int i = num.size() - 1; i >= 0; --i) {
        result.push_back(num[i]);
        count++;

        // adiciona ponto após cada 3 dígitos,
        // exceto se for o último grupo
        if (count == 3 && i != 0) {
            result.push_back('.');
            count = 0;
        }
    }

    // resultado está invertido, então invertemos de volta
    std::reverse(result.begin(), result.end());
    return result;
}

uint64_t millis() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)(ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000ULL);
}

int main(int argc, char **argv) {
	uint8_t *gTableXCPU = new uint8_t[COUNT_GTABLE_POINTS * SIZE_GTABLE_POINT];
	uint8_t *gTableYCPU = new uint8_t[COUNT_GTABLE_POINTS * SIZE_GTABLE_POINT];

	loadGTable(gTableXCPU, gTableYCPU);

	GPUSecp *gpuSecp = new GPUSecp(gTableXCPU, gTableYCPU);
    
    bool stopGeneration = false;
    uint8_t getStartKey[SIZE_PRIV_KEY];
    uint8_t getActualKey[SIZE_PRIV_KEY];
    uint8_t getLastKey[SIZE_PRIV_KEY];
    char wifResult[2 * SIZE_PRIV_KEY];
    char privKeyHex[2 * SIZE_PRIV_KEY + 1];
    uint64_t iteration = 0;
    uint64_t accumulatedDeltaTime = 0;
    
    const char *startKey = INITIAL_NUMBER;
    uint8_t *target_ripemd160_hash_bytes = base58_to_hash160(TARGET_ADDRESS);

    // Inicializa getStartKey com a chave salva no arquivo csv
    std::ifstream infile("Progresso.csv");
    if (infile.is_open()) {
        std::string lastKeyStr;
        if (std::getline(infile, lastKeyStr)) {
            decimalToPrivKey(lastKeyStr.c_str(), getStartKey);
            decimalToPrivKey(lastKeyStr.c_str(), getLastKey);
        }
        infile.close();
    } else {
        // Se não houver uma chave salva, usa o valor definido em startKey
        decimalToPrivKey(startKey, getStartKey);
        decimalToPrivKey(startKey, getLastKey);
    }
    
    uint64_t total_start_time = millis();
    uint64_t elapsed_seconds_prev = 0;
    uint64_t elapsed_seconds_prev2 = 0;

	while (true) {
		gpuSecp->doIterationSecp256k1Sequential(getStartKey, target_ripemd160_hash_bytes, iteration, getActualKey, wifResult, privKeyHex, &stopGeneration);

		if (stopGeneration) {
            printf("\n>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>ENCONTRADO<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<\n");
            printf("--------------------------------------------------------------------------------------------------\n");
            printf("Chave Privada (Hex): %s\n", privKeyHex);
            printf("WIF Comprimido: %s\n", wifResult);
            printf("--------------------------------------------------------------------------------------------------\n");
            std::ofstream outfile("WalletFound.csv");
            if (outfile.is_open()) {
                outfile << privKeyHex << std::endl;
                outfile << wifResult << std::endl;
                outfile.close();
            }
			break;
		}
        
        uint64_t current_time = millis() - total_start_time;
		uint64_t deltaTime = current_time - elapsed_seconds_prev;

		if (deltaTime >= SECONDS_TO_MILLISECONDS(10)) {
            accumulatedDeltaTime += deltaTime;
                
            std::string decimalValue = bigToDecimal(getActualKey);

		    // Subtrai o offset inicial
            std::string processedKeys = subtractBigDecimal(decimalValue, getLastKey);
                
		    std::string keysPerSecondStr = formatNumber(divideBigIntByUint64(processedKeys, deltaTime / 1000));

            memcpy(getLastKey, getActualKey, SIZE_PRIV_KEY);

            int64_t total = (int64_t)accumulatedDeltaTime / 1000;
            int64_t hours   = total / 3600;
            int64_t minutes = (total % 3600) / 60;
            int64_t seconds = total % 60;

            printf("Tempo: %02" PRId64 ":%02" PRId64 ":%02" PRId64 " Chave: %s  Chaves/segundo: %s\n", hours, minutes, seconds, decimalValue.c_str(),  keysPerSecondStr.c_str());

            std::ofstream outfile("Progresso.csv");
            if (outfile.is_open()) {
                outfile << decimalValue << std::endl;
                outfile.close();
            }

		    elapsed_seconds_prev = current_time;
		}

		iteration++;
	}
    
    // Libera o espaço alocado por GPUSecp 
	gpuSecp->doFreeMemory();

    // Libera o espaço alocado por GTable
    free(gTableXCPU);
    free(gTableYCPU);

	return 0;
}
