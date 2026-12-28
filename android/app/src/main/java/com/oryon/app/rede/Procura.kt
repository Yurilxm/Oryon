package com.oryon.app.rede

import android.util.Log
import java.io.IOException
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetSocketAddress
import java.security.MessageDigest
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec
import kotlin.concurrent.thread

/** Deixa o PC pareado achar este celular. Quem não sabe o código não recebe resposta nenhuma. */
class Procura(private val segredo: ByteArray, porta: Int = Protocolo.PORTA) {
    private val socket = DatagramSocket(null).apply {
        reuseAddress = true
        bind(InetSocketAddress(porta))
    }

    fun iniciar() {
        thread(name = "oryon-procura") {
            val pacote = DatagramPacket(ByteArray(64), 64)
            while (!socket.isClosed) {
                try {
                    pacote.length = 64
                    socket.receive(pacote)
                    val resposta = responder(segredo, pacote.data.copyOf(pacote.length)) ?: continue
                    socket.send(DatagramPacket(resposta, resposta.size, pacote.socketAddress))
                } catch (e: IOException) {
                    if (socket.isClosed) return@thread
                    Log.w("OryonProcura", "Falha na procura: ${e.message}")
                    Thread.sleep(500)
                }
            }
        }
    }

    fun parar() = socket.close()

    companion object {
        private const val NUMERO = 16
        private const val PROVA = 16
        private val PERGUNTA = "ORYP".toByteArray() + Protocolo.VERSAO.toByte()
        private val RESPOSTA = "ORYR".toByteArray() + Protocolo.VERSAO.toByte()

        /** @return null se a pergunta não veio do PC pareado */
        fun responder(segredo: ByteArray, pergunta: ByteArray): ByteArray? {
            val inicio = PERGUNTA.size
            if (pergunta.size != inicio + NUMERO + PROVA || !pergunta.copyOf(inicio).contentEquals(PERGUNTA)) return null
            val numero = pergunta.copyOfRange(inicio, inicio + NUMERO)
            val certa = MessageDigest.isEqual(prova(segredo, "oryon-1-procura", numero), pergunta.copyOfRange(inicio + NUMERO, pergunta.size))
            return if (certa) RESPOSTA + prova(segredo, "oryon-1-achado", numero) else null
        }

        private fun prova(segredo: ByteArray, rotulo: String, numero: ByteArray): ByteArray =
            Mac.getInstance("HmacSHA256").run {
                init(SecretKeySpec(segredo, "HmacSHA256"))
                update(rotulo.toByteArray(Charsets.US_ASCII))
                doFinal(numero).copyOf(PROVA)
            }
    }
}
