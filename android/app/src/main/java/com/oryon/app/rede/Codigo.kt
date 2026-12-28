package com.oryon.app.rede

import java.security.MessageDigest
import java.security.SecureRandom
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec

/** Código de pareamento: 80 bits em Base32, 16 letras. */
object Codigo {
    private const val LETRAS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"
    const val TAMANHO = 16
    private const val QR = "oryon:1:"

    fun gerar(sorteio: SecureRandom = SecureRandom()): String =
        String(CharArray(TAMANHO) { LETRAS[sorteio.nextInt(LETRAS.length)] })

    /** "ABCD EFGH IJKL MNOP", mais fácil de copiar. */
    fun legivel(codigo: String): String = codigo.chunked(4).joinToString(" ")

    /** @return o código dentro do QR do PC, ou null se o QR é de outra coisa */
    fun doQr(texto: String): String? = texto.removePrefix(QR).takeIf { c ->
        texto.startsWith(QR) && c.length == TAMANHO && c.all { it in LETRAS }
    }

    fun segredo(codigo: String): ByteArray {
        require(codigo.length == TAMANHO) { "Código com tamanho errado" }
        val saida = ByteArray(TAMANHO * 5 / 8)
        var acumulado = 0
        var bits = 0
        var i = 0
        for (letra in codigo) {
            val valor = LETRAS.indexOf(letra)
            require(valor >= 0) { "Letra inválida no código" }
            acumulado = (acumulado shl 5 or valor) and 0xFFF
            bits += 5
            if (bits >= 8) {
                bits -= 8
                saida[i++] = (acumulado shr bits).toByte()
            }
        }
        return saida
    }
}

/** Prova de que o outro lado sabe o código, presa ao certificado que ele está vendo. */
class Autenticacao(private val segredo: ByteArray, private val certificado: ByteArray) {
    fun provaDoPc(numeroCelular: ByteArray, numeroPc: ByteArray) = prova("oryon-1-pc", numeroCelular, numeroPc)
    fun provaDoCelular(numeroCelular: ByteArray, numeroPc: ByteArray) = prova("oryon-1-celular", numeroCelular, numeroPc)

    fun confere(esperada: ByteArray, recebida: ByteArray): Boolean = MessageDigest.isEqual(esperada, recebida)

    private fun prova(rotulo: String, numeroCelular: ByteArray, numeroPc: ByteArray): ByteArray =
        Mac.getInstance("HmacSHA256").run {
            init(SecretKeySpec(segredo, "HmacSHA256"))
            update(rotulo.toByteArray(Charsets.US_ASCII))
            update(certificado)
            update(numeroCelular)
            doFinal(numeroPc)
        }
}
