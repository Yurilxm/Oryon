package com.oryon.app.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.oryon.app.Estado
import com.oryon.app.camera.Ajuste
import com.oryon.app.rede.Codigo
import com.oryon.app.servico.Ociosidade
import kotlin.math.roundToInt

private val Cores = darkColorScheme(
    primary = Color(0xFF4FC3F7),
    onPrimary = Color(0xFF00131C),
    background = Color(0xFF050506),
    surface = Color(0xFF141416),
    surfaceContainerHighest = Color(0xFF1A1A1D),
    onSurfaceVariant = Color(0xFFA8A8AD),
    error = Color(0xFFEF5350),
)

val Estado.ativo get() = this != Estado.Parado && this !is Estado.Falha

@Composable
fun TelaPrincipal(
    estado: Estado,
    frontal: Boolean,
    ajuste: Ajuste,
    endereco: String?,
    codigo: String,
    paradaMinutos: Int,
    cameraNegada: Boolean,
    aoIniciar: () -> Unit,
    aoParear: () -> Unit,
    aoParar: () -> Unit,
    aoTrocar: () -> Unit,
    aoAjustar: (Ajuste) -> Unit,
    aoMudarParada: (Int) -> Unit,
    aoNovoCodigo: () -> Unit,
    aoAbrirAjustes: () -> Unit,
) = MaterialTheme(colorScheme = Cores) {
    Surface(Modifier.fillMaxSize(), color = Cores.background) {
        Column(
            Modifier.safeDrawingPadding().verticalScroll(rememberScrollState()).padding(24.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            Text("Oryon", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold)
            Situacao(estado)
            Card(Modifier.fillMaxWidth()) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    // Desligado em vez de sumir: os botões abaixo não podem mudar de lugar sob o dedo
                    OutlinedButton(aoParear, Modifier.fillMaxWidth(), enabled = !estado.ativo) { Text("Parear com o computador") }
                    Spacer(Modifier.height(8.dp))
                    Rotulo("Se preferir digitar no computador: endereço")
                    Text(
                        endereco ?: "Conecte o celular ao Wi-Fi",
                        style = MaterialTheme.typography.titleLarge,
                        fontFamily = FontFamily.Monospace,
                    )
                    Spacer(Modifier.height(8.dp))
                    Rotulo("Código")
                    Text(
                        Codigo.legivel(codigo),
                        style = MaterialTheme.typography.titleLarge,
                        fontFamily = FontFamily.Monospace,
                    )
                    TextButton(aoNovoCodigo, enabled = !estado.ativo) { Text("Gerar outro código") }
                }
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Câmera ${if (frontal) "frontal" else "traseira"}", Modifier.weight(1f))
                OutlinedButton(aoTrocar) { Text("Trocar") }
            }
            Imagem(ajuste, aoAjustar)
            Parada(paradaMinutos, aoMudarParada)
            if (estado.ativo) {
                OutlinedButton(aoParar, Modifier.fillMaxWidth()) { Text("Parar") }
            } else {
                Button(aoIniciar, Modifier.fillMaxWidth()) { Text("Iniciar") }
            }
            if (cameraNegada) {
                Text("O Oryon precisa da permissão da câmera para transmitir.", color = Cores.error)
                TextButton(aoAbrirAjustes) { Text("Abrir ajustes do app") }
            }
        }
    }
}

@Composable
private fun Imagem(ajuste: Ajuste, aoAjustar: (Ajuste) -> Unit) = Column {
    Text("Brilho ${Ajuste.legivel(ajuste.brilho)}")
    Slider(
        value = ajuste.brilho.toFloat(),
        onValueChange = { aoAjustar(ajuste.copy(brilho = it.roundToInt())) },
        valueRange = -Ajuste.LIMITE.toFloat()..Ajuste.LIMITE.toFloat(),
        steps = Ajuste.LIMITE * 2 - 1,
        modifier = Modifier.semantics {
            contentDescription = "Brilho"
            stateDescription = Ajuste.legivel(ajuste.brilho)
        },
    )
    Row(
        Modifier.fillMaxWidth().toggleable(ajuste.poucaLuz, role = Role.Switch) { aoAjustar(ajuste.copy(poucaLuz = it)) },
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text("Pouca luz")
            Rotulo("Clareia mais só quando falta luz; o vídeo fica menos fluido")
        }
        Switch(ajuste.poucaLuz, onCheckedChange = null)
    }
}

@Composable
private fun Parada(minutos: Int, aoMudar: (Int) -> Unit) = Column {
    Text("Parar sozinho sem uso")
    Rotulo("Conta só com a câmera desligada; nunca corta uma transmissão")
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        for (opcao in Ociosidade.OPCOES) {
            FilterChip(selected = opcao == minutos, onClick = { aoMudar(opcao) }, label = { Text(Ociosidade.legivel(opcao)) })
        }
    }
}

@Composable
private fun Rotulo(texto: String) =
    Text(texto, style = MaterialTheme.typography.labelMedium, color = Cores.onSurfaceVariant)

@Composable
private fun Situacao(estado: Estado) {
    val (cor, texto) = when (estado) {
        Estado.Parado -> Cores.onSurfaceVariant to "Parado"
        Estado.Preparando -> Cores.primary to "Preparando"
        Estado.Aguardando -> Cores.primary to "Aguardando o computador. A câmera está desligada."
        Estado.Transmitindo -> Cores.error to "Transmitindo. A câmera está ligada."
        Estado.EmEspera -> Cores.primary to "Conectado. A câmera está desligada até algum app do computador usar."
        Estado.CameraOcupada -> Cores.primary to "Outro app está usando a câmera. O vídeo volta quando ele soltar."
        is Estado.Falha -> Cores.error to estado.texto
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Box(Modifier.size(12.dp).background(cor, CircleShape))
        Text(texto, style = MaterialTheme.typography.titleMedium)
    }
}
