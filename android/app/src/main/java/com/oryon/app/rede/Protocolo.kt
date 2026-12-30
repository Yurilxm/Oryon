package com.oryon.app.rede

import java.io.DataInputStream
import java.io.IOException
import java.io.OutputStream
import java.nio.ByteBuffer

class Mensagem(val tipo: Int, val dados: ByteArray)

/** Formato das mensagens. A descrição completa está em protocolo/README.md. */
object Protocolo {
    const val VERSAO = 1
    const val PORTA = 47800
    const val TAMANHO_NUMERO = 32
    const val TAMANHO_PROVA = 32
    const val MAX_DO_PC = 1024

    const val OLA = 1
    const val PROVA_CELULAR = 2
    const val CONFIG = 3
    const val QUADRO = 4
    const val PONG = 5
    const val FIM = 6
    const val PAUSA = 7
    const val PROVA_PC = 64
    const val PING = 65
    const val PEDIR_CHAVE = 66
    const val USO = 67

    const val FIM_CODIGO_ERRADO = 1
    const val FIM_SUBSTITUIDO = 2
    const val FIM_PARADO = 3
    const val FIM_SEM_CAMERA = 4

    /** Lê uma mensagem do PC. O tamanho é conferido antes de reservar memória. */
    fun ler(entrada: DataInputStream, maximo: Int = MAX_DO_PC): Mensagem {
        val tipo = entrada.readUnsignedByte()
        val tamanho = entrada.readInt()
        if (tamanho < 0 || tamanho > maximo) throw IOException("Mensagem com tamanho inválido: $tamanho")
        return Mensagem(tipo, ByteArray(tamanho).also(entrada::readFully))
    }

    /** Escreve de uma vez só, para sair em menos pacotes. */
    fun escrever(saida: OutputStream, tipo: Int, dados: ByteArray = ByteArray(0)) {
        saida.write(ByteBuffer.allocate(5 + dados.size).put(tipo.toByte()).putInt(dados.size).put(dados).array())
        saida.flush()
    }

    fun ola(numero: ByteArray): ByteArray = byteArrayOf(VERSAO.toByte()) + numero

    fun config(largura: Int, altura: Int, fps: Int, rotacao: Int, frontal: Boolean): ByteArray =
        ByteBuffer.allocate(8).putShort(largura.toShort()).putShort(altura.toShort()).put(fps.toByte())
            .putShort(rotacao.toShort()).put(if (frontal) 1 else 0).array()

    private const val ACEITA_USO = 4

    fun quadro(q: Quadro, envioUs: Long): ByteArray =
        ByteBuffer.allocate(21 + q.dados.size).putInt(q.numero)
            .put(((if (q.chave) 1 else 0) or (if (q.estimada) 2 else 0) or ACEITA_USO).toByte())
            .putLong(q.capturaUs).putLong(envioUs).put(q.dados).array()

    /** @return true se algo no PC precisa do vídeo */
    fun uso(dados: ByteArray): Boolean {
        if (dados.size != 1 || dados[0] !in 0..1) throw IOException("USO inválido")
        return dados[0].toInt() == 1
    }

    fun pong(t0: Long, chegadaUs: Long, saidaUs: Long): ByteArray =
        ByteBuffer.allocate(24).putLong(t0).putLong(chegadaUs).putLong(saidaUs).array()
}
