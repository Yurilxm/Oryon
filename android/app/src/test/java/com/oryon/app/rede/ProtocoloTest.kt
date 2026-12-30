package com.oryon.app.rede

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.DataInputStream
import java.io.EOFException
import java.io.File
import java.io.IOException
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

class ProtocoloTest {
    private val vetores = File(System.getProperty("oryon.vetores")!!).readLines()
        .filter { it.contains('=') }.associate { it.substringBefore('=') to it.substringAfter('=') }

    private fun hex(nome: String) = vetores.getValue(nome).chunked(2).map { it.toInt(16).toByte() }.toByteArray()
    private fun entrada(dados: ByteArray) = DataInputStream(ByteArrayInputStream(dados))

    @Test
    fun `autenticacao confere com os vetores do PC`() {
        val segredo = Codigo.segredo(vetores.getValue("codigo"))
        assertArrayEquals(hex("segredo"), segredo)
        val a = Autenticacao(segredo, hex("certificado"))
        assertArrayEquals(hex("provaPc"), a.provaDoPc(hex("numeroCelular"), hex("numeroPc")))
        assertArrayEquals(hex("provaCelular"), a.provaDoCelular(hex("numeroCelular"), hex("numeroPc")))
    }

    @Test
    fun `prova muda com o certificado de um intermediario`() {
        val segredo = hex("segredo")
        val outro = hex("certificado").also { it[0] = 99 }
        val certa = Autenticacao(segredo, hex("certificado"))
        val falsa = Autenticacao(segredo, outro).provaDoPc(hex("numeroCelular"), hex("numeroPc"))
        assertFalse(certa.confere(certa.provaDoPc(hex("numeroCelular"), hex("numeroPc")), falsa))
    }

    @Test
    fun `procura e qr conferem com os vetores do PC`() {
        val segredo = Codigo.segredo(vetores.getValue("codigo"))
        assertArrayEquals(hex("procuraResposta"), Procura.responder(segredo, hex("procuraPergunta")))
        assertNull(Procura.responder(ByteArray(10), hex("procuraPergunta"))) // outro PC: silêncio
        assertNull(Procura.responder(segredo, hex("procuraPergunta").copyOf(36)))
        assertNull(Procura.responder(segredo, ByteArray(37)))
        assertEquals(vetores.getValue("codigo"), Codigo.doQr(vetores.getValue("qr")))
        assertNull(Codigo.doQr("https://exemplo.com"))
        assertNull(Codigo.doQr("ORYONTESTE234567"))
        assertNull(Codigo.doQr("oryon:1:ORYONTESTE23456"))
    }

    @Test
    fun `ping lido e escrito como nos vetores`() {
        val m = Protocolo.ler(entrada(hex("mensagemPing")))
        assertEquals(Protocolo.PING, m.tipo)
        val saida = ByteArrayOutputStream()
        Protocolo.escrever(saida, m.tipo, m.dados)
        assertArrayEquals(hex("mensagemPing"), saida.toByteArray())
    }

    @Test
    fun `uso lido como nos vetores e recusado fora do formato`() {
        for ((nome, esperado) in listOf("mensagemSemUso" to false, "mensagemEmUso" to true)) {
            val m = Protocolo.ler(entrada(hex(nome)))
            assertEquals(Protocolo.USO, m.tipo)
            assertEquals(esperado, Protocolo.uso(m.dados))
        }
        for (errado in listOf(byteArrayOf(), byteArrayOf(2), byteArrayOf(-1), byteArrayOf(1, 1))) {
            assertThrows(IOException::class.java) { Protocolo.uso(errado) }
        }
    }

    @Test
    fun `quadro avisa que aceita USO sem mexer nas outras marcas`() {
        fun marcas(chave: Boolean, estimada: Boolean) =
            Protocolo.quadro(Quadro(byteArrayOf(9), chave, 0, estimada), 0)[4].toInt()
        assertEquals(listOf(4, 5, 6, 7), listOf(marcas(false, false), marcas(true, false), marcas(false, true), marcas(true, true)))
    }

    @Test
    fun `tamanho absurdo ou negativo e recusado antes de reservar memoria`() {
        assertThrows(IOException::class.java) { Protocolo.ler(entrada(byteArrayOf(65, 0x7F, -1, -1, -1))) }
        assertThrows(IOException::class.java) { Protocolo.ler(entrada(byteArrayOf(65, -1, -1, -1, -1))) }
        assertThrows(EOFException::class.java) { Protocolo.ler(entrada(byteArrayOf(65, 0, 0, 0, 8, 1))) }
    }

    @Test
    fun `codigo gerado e valido e legivel`() {
        repeat(200) { assertEquals(10, Codigo.segredo(Codigo.gerar()).size) }
        assertEquals("ABCD EFGH IJKL MNOP", Codigo.legivel("ABCDEFGHIJKLMNOP"))
        assertThrows(IllegalArgumentException::class.java) { Codigo.segredo("ABC") }
        assertThrows(IllegalArgumentException::class.java) { Codigo.segredo("ABCDEFGHIJKLMNO1") }
        assertTrue(Codigo.gerar() != Codigo.gerar())
    }
}
