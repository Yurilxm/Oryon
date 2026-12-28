package com.oryon.app.camera

import android.content.Context
import android.hardware.camera2.CameraCaptureSession
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraManager
import android.hardware.camera2.CameraMetadata
import android.hardware.camera2.CaptureRequest
import android.hardware.camera2.CaptureResult
import android.hardware.camera2.TotalCaptureResult
import android.util.Log
import android.util.Range
import android.util.Size
import android.view.OrientationEventListener
import android.view.Surface
import androidx.annotation.OptIn
import androidx.camera.camera2.interop.Camera2CameraControl
import androidx.camera.camera2.interop.Camera2CameraInfo
import androidx.camera.camera2.interop.Camera2Interop
import androidx.camera.camera2.interop.CaptureRequestOptions
import androidx.camera.camera2.interop.ExperimentalCamera2Interop
import androidx.camera.core.Camera
import androidx.camera.core.CameraSelector
import androidx.camera.core.CameraState
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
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
import java.util.concurrent.Executors
import kotlin.coroutines.resume
import kotlinx.coroutines.suspendCancellableCoroutine

data class Formato(val largura: Int, val altura: Int, val rotacao: Int, val frontal: Boolean)

@Suppress("DEPRECATION") // o CameraX 1.7 trocou estas classes por extensões; estas ainda valem
@OptIn(ExperimentalCamera2Interop::class)
/** Liga a câmera ao codificador. Tudo aqui roda na thread principal, menos [aoQuadro]. */
class Captura(
    private val contexto: Context,
    private val dono: LifecycleOwner,
    private val aoFormato: (Formato) -> Unit,
    private val aoQuadro: (Quadro) -> Unit,
    private val aoPerder: () -> Unit,
    private val aoFalhar: (String) -> Unit,
) {
    private val principal = ContextCompat.getMainExecutor(contexto)
    private var provedor: ProcessCameraProvider? = null
    private var uso: Preview? = null
    private var camera: Camera? = null
    private var ajuste = Ajuste()
    private var exposicao: Exposicao? = null
    private var medidas = 0
    private var seletor: CameraSelector? = null
    private val semControle = mutableSetOf<CameraSelector>() // prometem controle manual e não obedecem
    private val medidor = Executors.newSingleThreadExecutor()

    @Volatile
    private var usada: Leitura? = null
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
        val info = Camera2CameraInfo.from(p.getCameraInfo(seletor))
        exposicao = if (seletor in semControle) null else controle(info)
        this.seletor = seletor
        val faixas = p.getCameraInfo(seletor).supportedFrameRateRanges.map { it.lower..it.upper }
        val fps = Ajuste.faixa(ajuste.poucaLuz && exposicao == null, Codificador.FPS, faixas)
        usada = null
        val construtor = Preview.Builder()
            .setResolutionSelector(
                ResolutionSelector.Builder()
                    .setAspectRatioStrategy(AspectRatioStrategy.RATIO_16_9_FALLBACK_AUTO_STRATEGY)
                    .setResolutionStrategy(
                        ResolutionStrategy(Size(1280, 720), ResolutionStrategy.FALLBACK_RULE_CLOSEST_HIGHER_THEN_LOWER)
                    )
                    .build()
            )
            .setTargetFrameRate(Range(fps.first, fps.last))
        if (exposicao != null) Camera2Interop.Extender(construtor).setSessionCaptureCallback(leitor)
        val novo = construtor.build()
        novo.setSurfaceProvider(principal) { entregar(it, frontal) }
        uso = novo
        try {
            val ligada = if (exposicao == null) p.bindToLifecycle(dono, seletor, novo)
            else p.bindToLifecycle(dono, seletor, novo, medicao())
            camera = ligada
            aplicarBrilho()
            ligada.cameraInfo.cameraState.observe(dono) { estado ->
                val erro = estado.error ?: return@observe
                if (uso !== novo) return@observe
                Log.w("OryonCaptura", "Erro ${erro.code} da câmera")
                if (erro.code !in PASSAGEIROS) return@observe aoFalhar(explicar(erro.code))
                desligar()
                aoPerder()
            }
            posicao.enable()
        } catch (e: IllegalArgumentException) {
            aoFalhar("A câmera não aceitou a configuração")
        }
    }

    /** Espera nenhum outro app estar com a câmera. */
    suspend fun esperarLivre(frontal: Boolean) {
        val p = provedor ?: return
        val seletor = if (frontal) CameraSelector.DEFAULT_FRONT_CAMERA else CameraSelector.DEFAULT_BACK_CAMERA
        val desejada = Camera2CameraInfo.from(p.getCameraInfo(seletor)).cameraId
        val cameras = contexto.getSystemService(CameraManager::class.java)
        suspendCancellableCoroutine { espera ->
            // O Android avisa já ao registrar se ela estiver livre
            val aviso = object : CameraManager.AvailabilityCallback() {
                override fun onCameraAvailable(id: String) {
                    if (id != desejada || !espera.isActive) return
                    cameras.unregisterAvailabilityCallback(this)
                    espera.resume(Unit)
                }
            }
            cameras.registerAvailabilityCallback(principal, aviso)
            espera.invokeOnCancellation { cameras.unregisterAvailabilityCallback(aviso) }
        }
    }

    /** Só para câmeras que deixam escolher tempo e ISO. */
    private fun controle(info: Camera2CameraInfo): Exposicao? {
        val recursos = info.getCameraCharacteristic(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES) ?: return null
        if (CameraMetadata.REQUEST_AVAILABLE_CAPABILITIES_MANUAL_SENSOR !in recursos) return null
        val iso = info.getCameraCharacteristic(CameraCharacteristics.SENSOR_INFO_SENSITIVITY_RANGE) ?: return null
        val analogico = info.getCameraCharacteristic(CameraCharacteristics.SENSOR_MAX_ANALOG_SENSITIVITY) ?: iso.upper
        return Exposicao(iso.lower, analogico.coerceIn(iso.lower, iso.upper), iso.upper)
    }

    private val leitor = object : CameraCaptureSession.CaptureCallback() {
        override fun onCaptureCompleted(s: CameraCaptureSession, pedido: CaptureRequest, r: TotalCaptureResult) {
            val tempo = r.get(CaptureResult.SENSOR_EXPOSURE_TIME) ?: return
            val iso = r.get(CaptureResult.SENSOR_SENSITIVITY) ?: return
            usada = Leitura(tempo, iso)
        }
    }

    /** Uma cópia pequena da imagem, só para saber se está clara. */
    private fun medicao(): ImageAnalysis {
        val controle = exposicao
        var n = 0
        return ImageAnalysis.Builder()
            .setResolutionSelector(
                ResolutionSelector.Builder()
                    .setResolutionStrategy(ResolutionStrategy(Size(320, 240), ResolutionStrategy.FALLBACK_RULE_CLOSEST_HIGHER_THEN_LOWER))
                    .build()
            )
            .setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST)
            .build()
            .also { uso ->
                uso.setAnalyzer(medidor) { imagem ->
                    val luma = imagem.use { if (n++ % MEDIR_A_CADA == 0) luma(it) else null } ?: return@setAnalyzer
                    principal.execute { if (exposicao === controle) ajustarSensor(luma) }
                }
            }
    }

    private fun luma(imagem: ImageProxy): Double {
        val y = imagem.planes[0]
        return Exposicao.luma(imagem.width, imagem.height) { c, l -> y.buffer.get(l * y.rowStride + c * y.pixelStride).toInt() and 0xFF }
    }

    private fun ajustarSensor(luma: Double) {
        val e = exposicao ?: return
        val lida = usada ?: return
        val mudou = e.medir(luma, lida, ajuste.brilho / 2f, ajuste.poucaLuz)
        if (++medidas % 50 == 0) { // a cada 10 s, para diagnóstico pelo cabo
            Log.i("OryonExposicao", "luma=${luma.toInt()} ${lida.exposicaoNs / 1000}us/ISO${lida.iso} ${if (e.manual != null) "manual" else "automático"}")
        }
        if (!mudou) return
        val c = Camera2CameraControl.from((camera ?: return).cameraControl)
        val m = e.manual
        Log.i("OryonExposicao", "luma=${luma.toInt()} usada=${lida.exposicaoNs / 1000}us/ISO${lida.iso} -> " +
            if (m != null) "${m.exposicaoNs / 1000}us/ISO${m.iso}" else if (e.desistiu) "automático (a câmera não obedeceu)" else "automático")
        if (e.desistiu) seletor?.let(semControle::add)
        if (m == null) {
            c.clearCaptureRequestOptions()
            return
        }
        c.setCaptureRequestOptions(
            CaptureRequestOptions.Builder()
                .setCaptureRequestOption(CaptureRequest.CONTROL_AE_MODE, CameraMetadata.CONTROL_AE_MODE_OFF)
                .setCaptureRequestOption(CaptureRequest.SENSOR_EXPOSURE_TIME, m.exposicaoNs)
                .setCaptureRequestOption(CaptureRequest.SENSOR_SENSITIVITY, m.iso)
                .setCaptureRequestOption(CaptureRequest.SENSOR_FRAME_DURATION, Exposicao.quadroNs(m.exposicaoNs))
                .build()
        )
    }

    /** @return false se a mudança só vale religando a câmera */
    fun ajustar(novo: Ajuste): Boolean {
        if (novo.poucaLuz != ajuste.poucaLuz && exposicao?.desistiu != false) return false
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
        exposicao = null
        provedor?.unbindAll()
    }

    /** Depois disto, não serve mais. */
    fun encerrar() {
        desligar()
        medidor.shutdown()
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
        CameraState.ERROR_CAMERA_DISABLED -> "A câmera está bloqueada neste celular"
        CameraState.ERROR_DO_NOT_DISTURB_MODE_ENABLED -> "O modo Não perturbe bloqueou a câmera"
        else -> "Falha na câmera (código $codigo)"
    }

    companion object {
        private val PASSAGEIROS = setOf(
            CameraState.ERROR_CAMERA_IN_USE, CameraState.ERROR_MAX_CAMERAS_IN_USE, CameraState.ERROR_OTHER_RECOVERABLE_ERROR
        )

        /** Cerca de 5 vezes por segundo: dá tempo de a câmera obedecer antes da próxima conta. */
        private const val MEDIR_A_CADA = 6

        /** O sensor de posição e a rotação da tela contam em sentidos opostos. */
        fun rotacaoDaTela(graus: Int) = when (graus) {
            in 45 until 135 -> Surface.ROTATION_270
            in 135 until 225 -> Surface.ROTATION_180
            in 225 until 315 -> Surface.ROTATION_90
            else -> Surface.ROTATION_0
        }
    }
}
