package com.oryon.app.camera

import kotlin.math.pow

/** O que a câmera usou em um quadro. */
data class Leitura(val exposicaoNs: Long, val iso: Int) {
    /** Luz que chega à imagem: tempo vezes sensibilidade, em ms·ISO. */
    val total get() = exposicaoNs / 1e6 * iso
}

/**
 * Mantém 30 fps no escuro. O automático de alguns celulares para cedo (no moto g17, em ISO 914 na frontal) e
 * ignora o brilho pedido. Quando ele trava com a imagem escura, este controle assume o sensor e vai até o limite
 * analógico; quando a luz volta, devolve. Conta pura, para testar sem câmera.
 *
 * @param isoMaximo o maior ISO sem ganho digital
 * @param isoLimite o maior que a câmera aceita; só é usado além de [isoMaximo] se a pessoa pede mais brilho
 */
class Exposicao(private val isoMinimo: Int, private val isoMaximo: Int, private val isoLimite: Int) {
    /** Sensor sob nosso controle; null = automático da câmera. */
    var manual: Leitura? = null
        private set
    private var confirmacoes = 0
    private var totalDoAutomatico = 0.0
    private var ignorados = 0
    private var assentou = false
    private var isoReal = Int.MAX_VALUE
    private var tempoReal = Long.MAX_VALUE

    /** A câmera não obedeceu ao controle manual: fica no automático até religar. */
    var desistiu = false
        private set

    /**
     * @param luma média da imagem, de 0 a 255
     * @param usada o que a câmera informou no quadro
     * @param brilho em EV
     * @param poucaLuz deixa o fps cair até 15 quando a sensibilidade já está no limite
     * @return true se [manual] mudou
     */
    fun medir(luma: Double, usada: Leitura, brilho: Float, poucaLuz: Boolean = false): Boolean {
        if (desistiu) return false
        val alvo = (ALVO * 2.0.pow(brilho / GAMA)).coerceIn(30.0, 190.0)
        val falta = (alvo / luma.coerceAtLeast(2.0)).pow(GAMA) // quantas vezes mais luz
        val atual = manual

        if (atual == null) {
            val travado = usada.exposicaoNs >= EXPOSICAO_LONGA_NS && falta > 1.25
            if (!confirmar(travado)) return false
            totalDoAutomatico = usada.total
            manual = repartir(usada.total * falta.coerceAtMost(2.0), brilho, poucaLuz)
            assentou = false
            return true
        }

        // A câmera leva alguns quadros para obedecer; corrigir antes disso passaria do ponto
        if (usada.total / atual.total !in 0.85..1.15) {
            if (++ignorados < ESPERA) return false
            ignorados = 0
            if (usada.total > totalDoAutomatico * 1.1) { // obedece até certo ponto: esse passa a ser o limite
                if (usada.iso < atual.iso * 0.9) isoReal = usada.iso
                if (usada.exposicaoNs < atual.exposicaoNs * 0.9) tempoReal = usada.exposicaoNs
                manual = usada
            } else {
                desistiu = true
                manual = null
            }
            return true
        }
        ignorados = 0
        if (!assentou) { // a imagem medida ainda pode ser a anterior
            assentou = true
            return false
        }
        // Se menos luz do que o automático já dava basta, ele resolve sozinho
        if (confirmar(atual.total * falta < totalDoAutomatico * 0.7)) {
            manual = null
            return true
        }
        if (!poucaLuz && atual.exposicaoNs > TEMPO_NS) { // desligou o Pouca luz: os 30 fps voltam já
            manual = repartir(atual.total, brilho, false)
            assentou = false
            return true
        }
        if (falta in 0.85..1.18) return false // parado: mexer sempre faria a imagem pulsar
        val novo = repartir(atual.total * falta.pow(0.6).coerceIn(0.5, 1.6), brilho, poucaLuz)
        if (novo == atual) return false
        manual = novo
        assentou = false
        return true
    }

    private fun confirmar(condicao: Boolean): Boolean {
        confirmacoes = if (condicao) confirmacoes + 1 else 0
        if (confirmacoes < 3) return false
        confirmacoes = 0
        return true
    }

    /** Primeiro o tempo de um quadro, depois ISO, depois mais tempo (se puder) e só então ganho digital. */
    private fun repartir(total: Double, brilho: Float, poucaLuz: Boolean): Leitura {
        val iso = (total / (TEMPO_NS / 1e6)).toInt()
        if (iso < isoMinimo) return Leitura((total / isoMinimo * 1e6).toLong().coerceAtLeast(1_000_000), isoMinimo)
        val analogico = minOf(isoMaximo, isoReal)
        var ciclos = CICLOS
        if (poucaLuz) while (ciclos < CICLOS_POUCA_LUZ && ciclos * CICLO_NS / 1e6 * analogico < total) ciclos++
        val tempo = (ciclos * CICLO_NS).coerceAtMost(tempoReal)
        val teto = (isoMaximo * 2.0.pow(brilho.coerceAtLeast(0f).toDouble())).toInt()
            .coerceIn(isoMaximo, maxOf(isoMaximo, isoLimite)).coerceAtMost(isoReal)
        return Leitura(tempo, (total / (tempo / 1e6)).toInt().coerceIn(minOf(isoMinimo, teto), teto))
    }

    companion object {
        /** Um ciclo da luz de 60 Hz, com uma pequena folga para o sensor. Tempos inteiros não deixam a imagem piscar. */
        private const val CICLO_NS = 8_250_000L
        private const val CICLOS = 4 // 30 fps
        private const val CICLOS_POUCA_LUZ = 8 // 15 fps
        const val TEMPO_NS = CICLOS * CICLO_NS

        /** Duração do quadro que comporta esse tempo de luz, nunca menor que a de 30 fps. */
        fun quadroNs(exposicaoNs: Long) = maxOf(TEMPO_NS, exposicaoNs) * 100 / 99
        private const val EXPOSICAO_LONGA_NS = 28_000_000L
        private const val ESPERA = 15 // medidas, cerca de 3 s
        private const val ALVO = 110.0
        private const val GAMA = 2.2

        /** Média com o centro valendo o triplo: é onde fica o rosto. */
        fun luma(largura: Int, altura: Int, ponto: (x: Int, y: Int) -> Int): Double {
            var soma = 0L
            var peso = 0L
            for (y in 0 until altura step 8) for (x in 0 until largura step 8) {
                val p = if (x in largura / 4 until largura * 3 / 4 && y in altura / 4 until altura * 3 / 4) 3 else 1
                soma += ponto(x, y) * p
                peso += p
            }
            return if (peso == 0L) 0.0 else soma.toDouble() / peso
        }
    }
}
