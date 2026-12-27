package com.oryon.app.camera

import android.media.MediaCodec
import android.media.MediaCodecInfo.CodecCapabilities
import android.media.MediaCodecInfo.EncoderCapabilities
import android.media.MediaFormat
import android.os.Bundle
import android.os.Handler
import android.os.HandlerThread
import android.os.SystemClock
import android.util.Log
import android.view.Surface
import com.oryon.app.rede.Quadro

/** H.264 por hardware, ajustado para atraso baixo. A câmera desenha direto em [superficie]. */
class Codificador(
    largura: Int,
    altura: Int,
    private val aoQuadro: (Quadro) -> Unit,
    private val aoFalhar: (Exception) -> Unit,
) {
    private val linha = HandlerThread("oryon-codificador").apply { start() }
    private val codec: MediaCodec
    val superficie: Surface
    private var cabecalho = ByteArray(0)
    private var liberado = false
    private var avisou = false

    init {
        var criado: MediaCodec? = null
        try {
            criado = MediaCodec.createEncoderByType(TIPO)
            val capacidade = criado.codecInfo.getCapabilitiesForType(TIPO).encoderCapabilities
            val formato = MediaFormat.createVideoFormat(TIPO, largura, altura).apply {
                setInteger(MediaFormat.KEY_COLOR_FORMAT, CodecCapabilities.COLOR_FormatSurface)
                setInteger(MediaFormat.KEY_BIT_RATE, BITS_POR_SEGUNDO)
                setInteger(MediaFormat.KEY_FRAME_RATE, FPS)
                setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
                setInteger(MediaFormat.KEY_MAX_B_FRAMES, 0)
                setInteger(MediaFormat.KEY_LATENCY, 1)
                setInteger(MediaFormat.KEY_PRIORITY, 0) // tempo real
                if (capacidade?.isBitrateModeSupported(EncoderCapabilities.BITRATE_MODE_CBR) == true) {
                    setInteger(MediaFormat.KEY_BITRATE_MODE, EncoderCapabilities.BITRATE_MODE_CBR)
                }
            }
            criado.setCallback(Retorno(), Handler(linha.looper))
            criado.configure(formato, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
            superficie = criado.createInputSurface()
            criado.start()
            codec = criado
        } catch (e: Exception) {
            criado?.release()
            linha.quitSafely()
            throw e
        }
    }

    fun pedirChave() = naLinha {
        codec.setParameters(Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_REQUEST_SYNC_FRAME, 0) })
    }

    /** Só depois de a câmera largar a superfície. */
    fun liberar() {
        naLinha {
            liberado = true
            try {
                codec.stop()
            } catch (_: IllegalStateException) {
                // já tinha falhado
            }
            codec.release()
            superficie.release()
        }
        linha.quitSafely()
    }

    private fun naLinha(acao: () -> Unit) {
        Handler(linha.looper).post { if (!liberado) acao() }
    }

    private inner class Retorno : MediaCodec.Callback() {
        override fun onInputBufferAvailable(c: MediaCodec, indice: Int) = Unit

        override fun onOutputBufferAvailable(c: MediaCodec, indice: Int, info: MediaCodec.BufferInfo) {
            if (liberado) return
            val buffer = c.getOutputBuffer(indice) ?: return
            val dados = ByteArray(info.size)
            buffer.position(info.offset)
            buffer.get(dados)
            c.releaseOutputBuffer(indice, false)
            if (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0) {
                cabecalho = dados
                return
            }
            if (dados.isEmpty()) return
            val chave = info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME != 0
            val agora = System.nanoTime() / 1000
            val captura = H264.capturaNoRelogio(info.presentationTimeUs, agora, SystemClock.elapsedRealtimeNanos() / 1000)
            if (captura == null && !avisou) {
                avisou = true
                Log.w("OryonCodificador", "Sem hora da captura: marca=${info.presentationTimeUs} monotonico=$agora boot=${SystemClock.elapsedRealtimeNanos() / 1000}")
            }
            aoQuadro(Quadro(if (chave) H264.comCabecalho(cabecalho, dados) else dados, chave, captura ?: agora, captura == null))
        }

        override fun onError(c: MediaCodec, e: MediaCodec.CodecException) {
            if (!liberado) aoFalhar(e)
        }

        override fun onOutputFormatChanged(c: MediaCodec, formato: MediaFormat) = Unit
    }

    companion object {
        const val FPS = 30
        private const val TIPO = MediaFormat.MIMETYPE_VIDEO_AVC
        private const val BITS_POR_SEGUNDO = 4_000_000
    }
}
