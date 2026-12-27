package com.oryon.app.camera

import android.view.Surface
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Test

class H264Test {
    private val sps = byteArrayOf(0, 0, 0, 1, 0x67, 1, 0, 0, 0, 1, 0x68, 2)
    private val chave = byteArrayOf(0, 0, 0, 1, 0x65, 3)

    @Test
    fun `cabecalho entra uma vez so`() {
        val completo = H264.comCabecalho(sps, chave)
        assertArrayEquals(sps + chave, completo)
        assertSame(completo, H264.comCabecalho(sps, completo))
        assertSame(chave, H264.comCabecalho(ByteArray(0), chave))
    }

    @Test
    fun `captura escolhe o relogio que a camera usou`() {
        val hora = 3_600_000_000L
        assertEquals(960_000L, H264.capturaNoRelogio(960_000, 1_000_000, 1_000_000 + hora))
        assertEquals(960_000L, H264.capturaNoRelogio(960_000 + hora, 1_000_000, 1_000_000 + hora))
        assertNull("marca sem sentido", H264.capturaNoRelogio(-99 * hora, 1_000_000, 1_000_000))
    }

    @Test
    fun `posicao do aparelho vira rotacao da tela`() {
        assertEquals(Surface.ROTATION_0, Captura.rotacaoDaTela(10))
        assertEquals(Surface.ROTATION_0, Captura.rotacaoDaTela(350))
        assertEquals(Surface.ROTATION_270, Captura.rotacaoDaTela(90))
        assertEquals(Surface.ROTATION_180, Captura.rotacaoDaTela(180))
        assertEquals(Surface.ROTATION_90, Captura.rotacaoDaTela(270))
    }
}
