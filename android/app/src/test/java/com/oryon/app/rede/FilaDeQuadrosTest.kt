package com.oryon.app.rede

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class FilaDeQuadrosTest {
    private fun quadro(chave: Boolean) = Quadro(ByteArray(1), chave, 0)

    @Test
    fun `comeca em um quadro-chave`() {
        val fila = FilaDeQuadros()
        fila.entrar(quadro(false))
        fila.entrar(quadro(true))
        assertTrue(fila.sair(0)!!.chave)
        assertNull(fila.sair(0))
    }

    @Test
    fun `rede lenta descarta tudo e recomeca na chave, pedindo uma vez`() {
        val fila = FilaDeQuadros(3)
        fila.entrar(quadro(true))
        repeat(2) { assertFalse(fila.entrar(quadro(false))) }
        assertTrue("cheia: pede chave", fila.entrar(quadro(false)))
        assertNull(fila.sair(0))
        assertFalse("já pediu", fila.entrar(quadro(false)))
        fila.entrar(quadro(true))
        val q = fila.sair(0)!!
        assertTrue(q.chave)
        assertEquals("o número conta os descartados", 5, q.numero)
    }

    @Test
    fun `chave que chega com a fila cheia e aproveitada`() {
        val fila = FilaDeQuadros(1)
        fila.entrar(quadro(true))
        assertFalse(fila.entrar(quadro(true)))
        assertEquals(1, fila.sair(0)!!.numero)
    }

    @Test
    fun `fechar acorda quem espera`() {
        val fila = FilaDeQuadros()
        Thread { Thread.sleep(50); fila.fechar() }.start()
        val antes = System.nanoTime()
        assertNull(fila.sair(5000))
        assertTrue(System.nanoTime() - antes < 2_000_000_000)
        assertTrue(fila.estaFechada)
    }
}
