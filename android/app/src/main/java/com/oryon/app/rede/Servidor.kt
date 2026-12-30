package com.oryon.app.rede

import android.util.Log
import java.io.Closeable
import java.io.DataInputStream
import java.io.IOException
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.ServerSocket
import java.net.Socket
import java.nio.ByteBuffer
import java.security.SecureRandom
import java.util.concurrent.Semaphore
import java.util.concurrent.atomic.AtomicBoolean
import javax.net.ssl.SSLContext
import javax.net.ssl.SSLSocket
import kotlin.concurrent.thread

/** Um PC já autenticado. Os quadros entram em [fila]; uma thread os envia. */
class Sessao internal constructor(private val socket: SSLSocket, private val entrada: DataInputStream) {
    val fila = FilaDeQuadros()
    private val saida = socket.outputStream
    private val escrita = Any()
    private val encerrada = AtomicBoolean()

    fun enviar(tipo: Int, dados: ByteArray) = synchronized(escrita) { Protocolo.escrever(saida, tipo, dados) }

    internal fun enviarQuadros() {
        try {
            while (!fila.estaFechada) {
                val quadro = fila.sair(1000) ?: continue
                synchronized(escrita) {
                    Protocolo.escrever(saida, Protocolo.QUADRO, Protocolo.quadro(quadro, agoraUs()))
                }
            }
        } catch (e: IOException) {
            Log.i(TAG, "Envio interrompido: ${e.message}")
            fechar()
        }
    }

    /** Fica aqui até o PC sair ou a rede cair. */
    internal fun atender(aoPedirChave: () -> Unit, aoMudarUso: (Boolean) -> Unit) {
        while (true) {
            val m = Protocolo.ler(entrada)
            val chegada = agoraUs()
            when (m.tipo) {
                Protocolo.PING -> {
                    if (m.dados.size != 8) throw IOException("PING inválido")
                    val t0 = ByteBuffer.wrap(m.dados).long
                    synchronized(escrita) {
                        Protocolo.escrever(saida, Protocolo.PONG, Protocolo.pong(t0, chegada, agoraUs()))
                    }
                }
                Protocolo.PEDIR_CHAVE -> aoPedirChave()
                Protocolo.USO -> aoMudarUso(Protocolo.uso(m.dados))
                else -> throw IOException("Mensagem inesperada: ${m.tipo}")
            }
        }
    }

    /** Avisa o motivo sem travar quem chamou: com a rede ruim, a escrita pode ficar presa. */
    fun encerrar(motivo: Int) {
        if (encerrada.get()) return
        val aviso = thread(name = "oryon-fim") {
            try {
                enviar(Protocolo.FIM, byteArrayOf(motivo.toByte()))
            } catch (_: IOException) {
            }
        }
        thread(name = "oryon-fechar") {
            aviso.join(500)
            fechar()
        }
    }

    internal fun fechar() {
        if (!encerrada.compareAndSet(false, true)) return
        fila.fechar()
        // Direto no TCP, sem a despedida do TLS, que esperaria uma escrita presa
        fecharBruto(socket)
    }

    internal companion object {
        const val TAG = "OryonServidor"
        fun agoraUs() = System.nanoTime() / 1000
        fun fecharBruto(socket: Closeable) = try {
            socket.close()
        } catch (_: IOException) {
        }
    }
}

/**
 * Espera o PC na rede local. Só um por vez: quem prova o código toma o lugar do anterior,
 * porque depois de uma queda a conexão velha ainda parece viva por alguns segundos.
 */
class Servidor(
    private val tls: SSLContext,
    private val autenticacao: Autenticacao,
    private val ouvinte: Ouvinte,
    porta: Int = Protocolo.PORTA,
) {
    interface Ouvinte {
        fun aoConectar(sessao: Sessao)
        fun aoPedirChave(sessao: Sessao)
        fun aoMudarUso(sessao: Sessao, emUso: Boolean)
        fun aoDesconectar(sessao: Sessao)
    }

    private val escuta = ServerSocket().apply {
        reuseAddress = true
        bind(InetSocketAddress(porta), 4)
    }
    private val vagas = Semaphore(4)
    private val trava = Any()
    private var atual: Sessao? = null
    private var parado = false

    fun iniciar() {
        thread(name = "oryon-escuta") {
            while (!escuta.isClosed) {
                val socket = try {
                    escuta.accept()
                } catch (e: IOException) {
                    if (!escuta.isClosed) Log.w(Sessao.TAG, "Falha ao aceitar conexão", e)
                    Thread.sleep(100)
                    continue
                }
                if (!daRedeLocal(socket.inetAddress) || !vagas.tryAcquire()) {
                    Sessao.fecharBruto(socket)
                    continue
                }
                thread(name = "oryon-conexao") { conversar(socket) }
            }
        }
    }

    fun parar() {
        Sessao.fecharBruto(escuta)
        synchronized(trava) {
            parado = true
            atual?.encerrar(Protocolo.FIM_PARADO)
            atual = null
        }
    }

    private fun conversar(bruto: Socket) {
        var naEspera = true
        var sessao: Sessao? = null
        try {
            bruto.tcpNoDelay = true
            bruto.sendBufferSize = 64 * 1024 // fila escondida no sistema também é atraso
            bruto.soTimeout = 5000
            val socket = tls.socketFactory.createSocket(bruto, bruto.inetAddress.hostAddress, bruto.port, true) as SSLSocket
            socket.useClientMode = false
            socket.enabledProtocols = arrayOf("TLSv1.3")
            socket.startHandshake()
            val entrada = DataInputStream(socket.inputStream)
            if (!autenticar(socket, entrada)) return

            val nova = Sessao(socket, entrada)
            sessao = nova
            vagas.release()
            naEspera = false
            synchronized(trava) {
                if (parado) return
                atual?.encerrar(Protocolo.FIM_SUBSTITUIDO)
                atual = nova
                ouvinte.aoConectar(nova)
            }
            thread(name = "oryon-envio") { nova.enviarQuadros() }
            nova.atender({ ouvinte.aoPedirChave(nova) }, { ouvinte.aoMudarUso(nova, it) })
        } catch (e: IOException) {
            Log.i(Sessao.TAG, "Conexão encerrada: ${e.message}")
        } finally {
            if (naEspera) vagas.release()
            sessao?.fechar()
            Sessao.fecharBruto(bruto)
            synchronized(trava) {
                if (sessao != null && atual === sessao) {
                    atual = null
                    ouvinte.aoDesconectar(sessao)
                }
            }
        }
    }

    private fun autenticar(socket: SSLSocket, entrada: DataInputStream): Boolean {
        val meu = ByteArray(Protocolo.TAMANHO_NUMERO).also(SecureRandom()::nextBytes)
        Protocolo.escrever(socket.outputStream, Protocolo.OLA, Protocolo.ola(meu))
        val m = Protocolo.ler(entrada)
        if (m.tipo != Protocolo.PROVA_PC || m.dados.size != Protocolo.TAMANHO_NUMERO + Protocolo.TAMANHO_PROVA) return false
        val dele = m.dados.copyOf(Protocolo.TAMANHO_NUMERO)
        val prova = m.dados.copyOfRange(Protocolo.TAMANHO_NUMERO, m.dados.size)
        if (!autenticacao.confere(autenticacao.provaDoPc(meu, dele), prova)) {
            Log.w(Sessao.TAG, "Código errado, conexão recusada")
            Thread.sleep(1000)
            Protocolo.escrever(socket.outputStream, Protocolo.FIM, byteArrayOf(Protocolo.FIM_CODIGO_ERRADO.toByte()))
            return false
        }
        Protocolo.escrever(socket.outputStream, Protocolo.PROVA_CELULAR, autenticacao.provaDoCelular(meu, dele))
        return true
    }

    /** Nunca atende a internet. Loopback é o cabo USB (adb forward). */
    private fun daRedeLocal(de: InetAddress) = de.isSiteLocalAddress || de.isLoopbackAddress || de.isLinkLocalAddress
}
