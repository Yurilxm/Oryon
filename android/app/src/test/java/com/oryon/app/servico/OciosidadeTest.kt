package com.oryon.app.servico

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class OciosidadeTest {
    @Test
    fun `prazo conta a partir do inicio da ociosidade`() {
        assertEquals(1_000L + 15 * 60_000, Ociosidade.prazo(1_000, 15))
        assertNull(Ociosidade.prazo(1_000, Ociosidade.NUNCA))
    }

    @Test
    fun `valor guardado que nao existe mais volta ao padrao`() {
        assertEquals(Ociosidade.PADRAO, Ociosidade.valida(7))
        assertEquals(Ociosidade.PADRAO, Ociosidade.valida(-1))
        for (opcao in Ociosidade.OPCOES) assertEquals(opcao, Ociosidade.valida(opcao))
        assertTrue(Ociosidade.PADRAO in Ociosidade.OPCOES)
    }

    @Test
    fun `opcoes legiveis`() {
        assertEquals(listOf("15 min", "30 min", "1 h", "Nunca"), Ociosidade.OPCOES.map(Ociosidade::legivel))
    }
}
