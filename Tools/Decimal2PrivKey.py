import hashlib
import ecdsa
import base58

decimal_number = 2060362413372579072576

def generate_keys_from_private():
    # --------- Chave Privada → WIF Comprimido ---------
    prefix = b'\x80'
    private_key_bytes = decimal_number.to_bytes(32, 'big')  # 32 bytes de chave privada
    extended_key = prefix + private_key_bytes + b'\x01'  # Adicionando o sufixo 0x01 para WIF comprimido
    checksum = hashlib.sha256(hashlib.sha256(extended_key).digest()).digest()[:4]
    wif = base58.b58encode(extended_key + checksum).decode()

    # --------- Gerar chave pública comprimida ---------
    sk = ecdsa.SigningKey.from_string(private_key_bytes, curve=ecdsa.SECP256k1)
    vk = sk.verifying_key
    x = vk.pubkey.point.x()
    y = vk.pubkey.point.y()
    
    # Determinar o prefixo dependendo da paridade de Y (chave pública comprimida)
    prefix_pub = b'\x02' if y % 2 == 0 else b'\x03'
    public_key_compressed = prefix_pub + x.to_bytes(32, 'big')

    # --------- Gerar endereço Bitcoin (P2PKH) ---------
    sha256_pubkey = hashlib.sha256(public_key_compressed).digest()
    ripemd160 = hashlib.new('ripemd160', sha256_pubkey).digest()
    mainnet_prefix = b'\x00'  # Prefixo para Bitcoin mainnet
    payload = mainnet_prefix + ripemd160
    checksum_addr = hashlib.sha256(hashlib.sha256(payload).digest()).digest()[:4]
    address = base58.b58encode(payload + checksum_addr).decode()

    return {
        'private_key_wif': wif,
        'address': address
    }

# Gerar as chaves e o endereço
result = generate_keys_from_private()

print("Endereço Bitcoin (Comprimido):", result['address'])
print("Chave privada (WIF Comprimido):", result['private_key_wif'])
