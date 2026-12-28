package com.oryon.app.ui

import androidx.activity.compose.BackHandler
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.view.LifecycleCameraController
import androidx.camera.view.PreviewView
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.material3.Button
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.content.ContextCompat
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.google.zxing.BinaryBitmap
import com.google.zxing.DecodeHintType
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.ReaderException
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader
import com.oryon.app.rede.Codigo
import java.util.concurrent.Executors

/** Lê o QR que o Oryon mostra no computador. As imagens não saem do aparelho. */
@Composable
fun LeitorDeQr(aoLer: (String) -> Unit, aoVoltar: () -> Unit) {
    val contexto = LocalContext.current
    val dono = LocalLifecycleOwner.current
    var outro by remember { mutableStateOf(false) }
    val camera = remember { LifecycleCameraController(contexto) }

    DisposableEffect(dono) {
        val leitor = Executors.newSingleThreadExecutor()
        val principal = ContextCompat.getMainExecutor(contexto)
        var achou = false
        camera.cameraSelector = CameraSelector.DEFAULT_BACK_CAMERA
        camera.setEnabledUseCases(LifecycleCameraController.IMAGE_ANALYSIS)
        camera.imageAnalysisBackpressureStrategy = ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST
        camera.setImageAnalysisAnalyzer(leitor) { imagem ->
            val texto = imagem.use(::lerQr) ?: return@setImageAnalysisAnalyzer
            principal.execute {
                val codigo = Codigo.doQr(texto)
                outro = codigo == null
                if (codigo != null && !achou) {
                    achou = true
                    aoLer(codigo)
                }
            }
        }
        camera.bindToLifecycle(dono)
        onDispose {
            camera.unbind()
            camera.clearImageAnalysisAnalyzer()
            leitor.shutdown()
        }
    }
    BackHandler(onBack = aoVoltar)
    Box(Modifier.fillMaxSize().background(Color.Black)) {
        AndroidView({ PreviewView(it).apply { controller = camera } }, Modifier.fillMaxSize())
        Column(
            Modifier.align(Alignment.BottomCenter).fillMaxWidth().background(Color(0xCC000000)).safeDrawingPadding().padding(24.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            Text(
                if (outro) "Este QR não é do Oryon. Aponte para o que aparece no programa do computador."
                else "No computador, abra o Oryon, clique em Parear celular e aponte a câmera para o QR.",
                color = Color.White,
            )
            Button(aoVoltar, Modifier.fillMaxWidth()) { Text("Cancelar") }
        }
    }
}

private fun lerQr(imagem: ImageProxy): String? {
    val y = imagem.planes[0]
    val dados = ByteArray(y.buffer.remaining()).also(y.buffer::get)
    return lerQr(dados, y.rowStride, imagem.width, imagem.height)
}

/** @param dados luminosidade, uma linha a cada [passo] bytes; o QR pode estar girado */
internal fun lerQr(dados: ByteArray, passo: Int, largura: Int, altura: Int): String? = try {
    // A última linha pode vir sem as sobras do passo
    val linhas = minOf(altura, dados.size / passo)
    val fonte = PlanarYUVLuminanceSource(dados, passo, linhas, 0, 0, largura, linhas, false)
    QRCodeReader().decode(BinaryBitmap(HybridBinarizer(fonte)), mapOf(DecodeHintType.TRY_HARDER to true)).text
} catch (_: ReaderException) {
    null
}
