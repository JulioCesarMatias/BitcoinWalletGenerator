import base58

wif = "KxMNCn7KTqjRvaX55cYDjs5BwqacYnPrX2cxED75fJGLTMTbMmdB"

def wif_to_private_key(wif_key):
    try:
        # Decodifica usando Base58Check
        decoded = base58.b58decode_check(wif_key)
    except ValueError as e:
        print(f"Erro ao decodificar WIF: {e}")
        return None, None

    # Verifica prefixo
    if decoded[0] != 0x80:
        print("Prefixo inválido. Não é uma chave WIF padrão da mainnet Bitcoin.")
        return None, None

    compressed = False
    # Checa se é chave comprimida (sufixo 0x01)
    if len(decoded) == 34 and decoded[-1] == 0x01:
        key_bytes = decoded[1:-1]  # Remove prefixo e sufixo
        compressed = True
    elif len(decoded) == 33:
        key_bytes = decoded[1:]  # Remove prefixo
    else:
        print("Formato de chave inválido.")
        return None, None

    return key_bytes, compressed

if __name__ == "__main__":
    private_key_bytes, compressed = wif_to_private_key(wif)
    
    if private_key_bytes:
        key_int = int.from_bytes(private_key_bytes, byteorder='big')
        print(f"Chave privada (decimal): {key_int}")
        print(f"Chave privada (hex): {private_key_bytes.hex()}")
