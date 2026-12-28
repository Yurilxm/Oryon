package com.oryon.app.camera

import kotlin.math.abs
import kotlin.math.pow
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** Imita a frontal do moto g17: automático com teto de 30 ms e ISO 914; sensor até ISO 3200; obedece com atraso. */
class ExposicaoTest {
    private class Cena(var luz: Double, val obedece: Boolean = true, val isoReal: Int = 19200) {
        val e = Exposicao(100, 3200, 19200)
        var mudancas = 0
        var luma = 0.0
        private val caminho = ArrayDeque<Leitura>()

        /** [luz]: quanto ms·ISO deixa a imagem no alvo do automático. */
        fun rodar(medidas: Int, brilho: Float = 0f) = repeat(medidas) {
            val pedida = e.manual?.takeIf { obedece }?.let { it.copy(iso = minOf(it.iso, isoReal)) }
                ?: (luz * 2.0.pow(brilho.toDouble())).coerceAtMost(30.0 * 914).let {
                    val tempo = minOf(30.0, it / 100)
                    Leitura((tempo * 1e6).toLong(), (it / tempo).toInt())
                }
            caminho.addLast(pedida)
            val usada = if (caminho.size > 2) caminho.removeFirst() else caminho.first()
            luma = (110 * (usada.total / luz).pow(1 / 2.2)).coerceAtMost(255.0)
            if (e.medir(luma, usada, brilho)) mudancas++
        }
    }

    @Test
    fun no_escuro_assume_e_chega_ao_brilho_certo_sem_pulsar() {
        val c = Cena(luz = 80_000.0) // quase 3 vezes o que o automático alcança
        c.rodar(1)
        assertTrue(c.luma < 75)
        c.rodar(50)
        assertNotNull(c.e.manual)
        assertEquals(Exposicao.TEMPO_NS, c.e.manual!!.exposicaoNs)
        assertTrue("luma ${c.luma}", abs(c.luma - 110) < 12)
        val antes = c.mudancas
        c.rodar(50)
        assertEquals(antes, c.mudancas)
    }

    @Test
    fun com_luz_fica_no_automatico() {
        val c = Cena(luz = 5_000.0)
        c.rodar(50)
        assertEquals(0, c.mudancas)
    }

    @Test
    fun devolve_quando_a_luz_volta_e_nao_oscila() {
        val c = Cena(luz = 80_000.0)
        c.rodar(50)
        c.luz = 8_000.0
        c.rodar(50)
        assertNull(c.e.manual)
        val antes = c.mudancas
        c.rodar(50)
        assertEquals(antes, c.mudancas)
        for (luz in 20_000..40_000 step 1_000) { // em volta do teto do automático
            val fronteira = Cena(luz.toDouble())
            fronteira.rodar(50)
            val m = fronteira.mudancas
            fronteira.rodar(60)
            assertEquals("luz $luz", m, fronteira.mudancas)
        }
    }

    @Test
    fun brilho_age_no_escuro_e_libera_mais_iso() {
        val c = Cena(luz = 150_000.0) // além do limite analógico
        c.rodar(50)
        assertEquals(3200, c.e.manual!!.iso)
        val normal = c.luma
        c.rodar(50, brilho = 1f)
        assertEquals(6400, c.e.manual!!.iso)
        assertTrue(c.luma > normal * 1.3)
        c.rodar(50, brilho = -2f)
        assertTrue(c.luma < normal)
    }

    @Test
    fun camera_que_nao_obedece_volta_ao_automatico_de_vez() {
        val c = Cena(luz = 200_000.0, obedece = false)
        c.rodar(100)
        assertTrue(c.e.desistiu)
        assertNull(c.e.manual)
        assertEquals(2, c.mudancas.coerceAtMost(2))
    }

    @Test
    fun aproxima_sem_passar_do_ponto() {
        val c = Cena(luz = 80_000.0)
        var maior = 0.0
        repeat(80) { c.rodar(1); maior = maxOf(maior, c.luma) }
        assertTrue("chegou a $maior", maior < 122)
    }

    @Test
    fun camera_que_obedece_so_ate_certo_ponto_fica_no_limite_dela() {
        val c = Cena(luz = 200_000.0, isoReal = 1800)
        c.rodar(100)
        assertEquals(1800, c.e.manual!!.iso)
        val antes = c.mudancas
        c.rodar(50)
        assertEquals(antes, c.mudancas)
    }

    @Test
    fun centro_pesa_mais() {
        assertEquals(100.0, Exposicao.luma(320, 240) { _, _ -> 100 }, 0.01)
        assertTrue(Exposicao.luma(320, 240) { x, y -> if (x in 80 until 240 && y in 60 until 180) 200 else 0 } > 90)
    }
}
