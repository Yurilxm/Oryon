package com.oryon.app.camera

import android.content.Context
import android.util.Range
import android.util.Size
import android.view.OrientationEventListener
import android.view.Surface
import androidx.camera.core.Camera
import androidx.camera.core.CameraSelector
import androidx.camera.core.CameraState
import androidx.camera.core.Preview
import androidx.camera.core.SurfaceRequest
import androidx.camera.core.resolutionselector.AspectRatioStrategy
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.lifecycle.awaitInstance
import androidx.core.content.ContextCompat
import androidx.lifecycle.LifecycleOwner
import com.oryon.app.rede.Quadro

data class Formato(val largura: Int, val altura: Int, val rotacao: Int, val frontal: Boolean)

/** Liga a câmera ao codificador. Tudo aqui roda na thread principal, menos [aoQuadro]. */
class Captura(
    private val contexto: Context,
    private val dono: LifecycleOwner,
    private val aoFormato: (Formato) -> Unit,
    private val aoQuadro: (Quadro) -> Unit,
    private val aoFalhar: (String) -> Unit,
) {
    private val principal = ContextCompat.getMainExecutor(contexto)
    private var provedor: ProcessCameraProvider? = null
    private var uso: Preview? = null
    private var camera: Camera? = null
    private var ajuste = Ajuste()
    private var codificador: Codificador? = null

    private val posicao = object : OrientationEventListener(contexto) {
        override fun onOrientationChanged(graus: Int) {
            if (graus != ORIENTATION_UNKNOWN) uso?.targetRotation = rotacaoDaTela(graus)
        }
    }

    /** Pode ser chamado de novo para trocar de câmera. */
    suspend fun ligar(frontal: Boolean, ajuste: Ajuste) {
        val p = provedor ?: ProcessCameraProvider.awaitInstance(contexto).also { provedor = it }
        val seletor = if (frontal) CameraSelector.DEFAULT_FRONT_CAMERA else CameraSelector.DEFAULT_BACK_CAMERA
        if (!p.hasCamera(seletor)) return aoFalhar("Este celular não tem essa câmera")
        p.unbindAll()
        camera = null
        this.ajuste = ajuste
        val faixas = p.getCameraInfo(seletor).supportedFrameRateRanges.map { it.lower..it.upper }
        val fps = Ajuste.faixa(ajuste.poucaLuz, Codificador.FPS, faixas)
        val novo = Preview.Builder()
            .setResolutionSelector(
                ResolutionSelector.Builder()
                    .setAspectRatioStrategy(AspectRatioStrategy.RATIO_16_9_FALLBACK_AUTO_STRATEGY)
                    .setResolutionStrategy(
                        ResolutionStrategy(Size(1280, 720), ResolutionStrategy.FALLBACK_RULE_CLOSEST_HIGHER_THEN_LOWER)
                    )
                    .build()
            )
            .setTargetFrameRate(Range(fps.first, fps.last))
            .build()
        novo.setSurfaceProvider(principal) { entregar(it, frontal) }
        uso = novo
        try {
            val ligada = p.bindToLifecycle(dono, seletor, novo)
            camera = ligada
            aplicarBrilho()
            ligada.cameraInfo.cameraState.observe(dono) { estado ->
                val erro = estado.error ?: return@observe
                if (uso === novo) aoFalhar(explicar(erro.code))
            }
            posicao.enable()
        } catch (e: IllegalArgumentException) {
            aoFalhar("A câmera não aceitou a configuração")
        }
    }

    /** @return false se a mudança só vale religando a câmera */
    fun ajustar(novo: Ajuste): Boolean {
        if (novo.poucaLuz != ajuste.poucaLuz) return false
        ajuste = novo
        aplicarBrilho()
        return true
    }

    private fun aplicarBrilho() {
        val c = camera ?: return
        val e = c.cameraInfo.exposureState
        if (!e.isExposureCompensationSupported) return
        val faixa = e.exposureCompensationRange
        c.cameraControl.setExposureCompensationIndex(ajuste.indice(e.exposureCompensationStep.toFloat(), faixa.lower, faixa.upper))
    }

    fun desligar() {
        posicao.disable()
        uso = null
        camera = null
        provedor?.unbindAll()
    }

    fun pedirChave() {
        codificador?.pedirChave()
    }

    private fun entregar(pedido: SurfaceRequest, frontal: Boolean) {
        val tamanho = pedido.resolution
        val novo = try {
            Codificador(tamanho.width, tamanho.height, aoQuadro) { falha ->
                principal.execute { aoFalhar("O codificador de vídeo parou: ${falha.message}") }
            }
        } catch (e: Exception) {
            pedido.willNotProvideSurface()
            aoFalhar("O celular não conseguiu codificar o vídeo")
            return
        }
        codificador = novo
        pedido.setTransformationInfoListener(principal) { info ->
            aoFormato(Formato(tamanho.width, tamanho.height, info.rotationDegrees, frontal))
        }
        pedido.provideSurface(novo.superficie, principal) {
            if (codificador === novo) codificador = null
            novo.liberar()
        }
    }

    private fun explicar(codigo: Int) = when (codigo) {
        CameraState.ERROR_CAMERA_IN_USE, CameraState.ERROR_MAX_CAMERAS_IN_USE -> "Outro app está usando a câmera"
        CameraState.ERROR_CAMERA_DISABLED -> "A câmera está bloqueada neste celular"
        CameraState.ERROR_DO_NOT_DISTURB_MODE_ENABLED -> "O modo Não perturbe bloqueou a câmera"
        else -> "Falha na câmera (código $codigo)"
    }

    companion object {
        /** O sensor de posição e a rotação da tela contam em sentidos opostos. */
        fun rotacaoDaTela(graus: Int) = when (graus) {
            in 45 until 135 -> Surface.ROTATION_270
            in 135 until 225 -> Surface.ROTATION_180
            in 225 until 315 -> Surface.ROTATION_90
            else -> Surface.ROTATION_0
        }
    }
}
