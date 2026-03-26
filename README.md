# Esse algoritimo usa CUDA para gerar milhares de carteiras por segundo para a resolução dos puzzles do site https://btcpuzzle.info/pt/puzzle

# Dependencias

    sudo apt install libgmp-dev

# Configuração (Dentro da extensão CudaBrainSecp.cpp):

    // Ponto inicial da geração de carteiras
    #define INITIAL_NUMBER "1625804966578372631578"

    // Carteira alvo que queremos encontrar
    #define TARGET_ADDRESS "1PWo3JeB9jrGwfHDNpdGK54CRas7fsVzXU"

# Compilar (O Makefile atual está configurado para trabalhar com a RTX2060, altere esse arquivo para usar com a sua GPU):

    make -f Makefile all
