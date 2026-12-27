package com.oryon.app.rede

import java.util.concurrent.TimeUnit
import java.util.concurrent.locks.ReentrantLock
import kotlin.concurrent.withLock

class Quadro(val dados: ByteArray, val chave: Boolean, val capturaUs: Long, val estimada: Boolean = false, val numero: Int = 0)

/**
 * Fila curta entre o codificador e a rede. Quando a rede não acompanha, joga fora o que
 * está velho e recomeça em um quadro-chave: vídeo ao vivo prefere falhar a atrasar.
 */
class FilaDeQuadros(private val maximo: Int = 8) {
    private val trava = ReentrantLock()
    private val chegou = trava.newCondition()
    private val fila = ArrayDeque<Quadro>()
    private var esperandoChave = true
    private var numero = 0
    private var fechada = false

    /** @return true se é preciso pedir um quadro-chave ao codificador */
    fun entrar(quadro: Quadro): Boolean = trava.withLock {
        val numerado = Quadro(quadro.dados, quadro.chave, quadro.capturaUs, quadro.estimada, numero++)
        if (fechada) return false
        var pedir = false
        if (fila.size >= maximo) {
            fila.clear()
            esperandoChave = true
            pedir = !quadro.chave
        }
        if (esperandoChave && !quadro.chave) return pedir
        esperandoChave = false
        fila.addLast(numerado)
        chegou.signal()
        pedir
    }

    /** @return o próximo quadro, ou null se o tempo acabou ou a fila foi fechada */
    fun sair(esperaMs: Long): Quadro? = trava.withLock {
        var resta = TimeUnit.MILLISECONDS.toNanos(esperaMs)
        while (fila.isEmpty() && !fechada && resta > 0) resta = chegou.awaitNanos(resta)
        if (fechada) null else fila.removeFirstOrNull()
    }

    val estaFechada: Boolean get() = trava.withLock { fechada }

    fun fechar() = trava.withLock {
        fechada = true
        fila.clear()
        chegou.signalAll()
    }
}
