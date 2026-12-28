package com.oryon.app.ui

import com.google.zxing.BarcodeFormat
import com.google.zxing.qrcode.QRCodeWriter
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class LeitorDeQrTest {
    @Test
    fun `le o QR no quadro da camera, mesmo girado e com sobra na linha`() {
        val texto = "oryon:1:ORYONTESTE234567"
        val qr = QRCodeWriter().encode(texto, BarcodeFormat.QR_CODE, 240, 240)
        val passo = 704
        for (girado in listOf(false, true)) {
            val dados = ByteArray(passo * 480 - 64) { 120 } // a última linha vem sem a sobra
            for (y in 0 until 240) for (x in 0 until 240) {
                val escuro = if (girado) qr[y, 239 - x] else qr[x, y]
                dados[(y + 100) * passo + x + 180] = if (escuro) 30 else 220.toByte()
            }
            assertEquals(texto, lerQr(dados, passo, 640, 480))
        }
        assertNull(lerQr(ByteArray(passo * 480) { 120 }, passo, 640, 480))
    }
}
