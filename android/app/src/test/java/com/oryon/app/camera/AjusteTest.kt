package com.oryon.app.camera

import org.junit.Assert.assertEquals
import org.junit.Test

class AjusteTest {
    @Test
    fun brilho_vira_indice_da_camera() {
        assertEquals(2, Ajuste(2).indice(0.5f, -4, 4)) // moto g17: +1 EV em passos de 1/2
        assertEquals(-4, Ajuste(-4).indice(0.5f, -4, 4))
        assertEquals(6, Ajuste(4).indice(1 / 3f, -9, 9))
        assertEquals(3, Ajuste(4).indice(0.5f, -3, 3)) // câmera que aceita menos
        assertEquals(0, Ajuste(4).indice(0f, 0, 0)) // câmera sem ajuste
    }

    @Test
    fun pouca_luz_so_muda_o_fps_quando_a_camera_permite() {
        val g17 = listOf(10..10, 15..15, 15..20, 20..20, 5..30, 30..30)
        assertEquals(30..30, Ajuste.faixa(false, 30, g17))
        assertEquals(15..20, Ajuste.faixa(true, 30, g17)) // e não 5..30, que cai demais
        assertEquals(15..30, Ajuste.faixa(true, 30, g17 + listOf(15..30)))
        assertEquals(30..30, Ajuste.faixa(true, 30, listOf(5..30, 30..30, 30..60)))
        assertEquals(30..30, Ajuste.faixa(true, 30, emptyList()))
    }

    @Test
    fun brilho_legivel() {
        assertEquals(listOf("−2", "−1,5", "−0,5", "0", "+0,5", "+1", "+2"), listOf(-4, -3, -1, 0, 1, 2, 4).map(Ajuste::legivel))
    }
}
