package com.oryon.app.camera

import android.content.Context
import androidx.core.content.edit
import kotlin.math.roundToInt
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/**
 * @param brilho em meios pontos de exposição, de -4 a +4 (-2 a +2 EV): inteiro para guardar e comparar sem sobra
 * @param poucaLuz deixa o fps cair para cada quadro receber mais luz
 */
data class Ajuste(val brilho: Int = 0, val poucaLuz: Boolean = false) {
    /** @param passo quanto vale cada índice desta câmera, em EV */
    fun indice(passo: Float, menor: Int, maior: Int): Int =
        if (passo <= 0) 0 else (brilho / 2f / passo).roundToInt().coerceIn(menor, maior)

    companion object {
        const val LIMITE = 4

        /** Abaixo disso a conversa fica ruim. A 15 fps, cada quadro recebe o dobro da luz de 30. */
        private const val FPS_MENOR = 15

        /** A faixa da câmera que desce mais perto de [FPS_MENOR], sem passar dele; sem nenhuma, o fps fixo. */
        fun faixa(poucaLuz: Boolean, fps: Int, faixas: List<IntRange>): IntRange =
            faixas.filter { poucaLuz && it.first in FPS_MENOR until fps && it.last <= fps }
                .minWithOrNull(compareBy({ it.first }, { -it.last })) ?: fps..fps

        fun legivel(brilho: Int): String {
            val meio = if (brilho % 2 != 0) ",5" else ""
            val sinal = if (brilho > 0) "+" else if (brilho < 0) "−" else ""
            return sinal + kotlin.math.abs(brilho) / 2 + meio
        }
    }
}

data class Ajustes(val frontal: Ajuste, val traseira: Ajuste) {
    fun da(cameraFrontal: Boolean) = if (cameraFrontal) frontal else traseira
}

/** Guarda um ajuste para cada câmera. Use na thread principal. */
class AjustesGuardados(contexto: Context) {
    private val dados = contexto.getSharedPreferences("imagem", Context.MODE_PRIVATE)
    private val atual = MutableStateFlow(Ajustes(ler(FRONTAL, BRILHO_INICIAL_FRONTAL), ler(TRASEIRA, 0)))
    val estado: StateFlow<Ajustes> = atual

    fun mudar(cameraFrontal: Boolean, novo: Ajuste) {
        val a = atual.value
        if (a.da(cameraFrontal) == novo) return
        atual.value = if (cameraFrontal) a.copy(frontal = novo) else a.copy(traseira = novo)
        val nome = if (cameraFrontal) FRONTAL else TRASEIRA
        dados.edit {
            putInt("$nome.brilho", novo.brilho)
            putBoolean("$nome.poucaLuz", novo.poucaLuz)
        }
    }

    private fun ler(nome: String, inicial: Int) = Ajuste(
        dados.getInt("$nome.brilho", inicial).coerceIn(-Ajuste.LIMITE, Ajuste.LIMITE),
        dados.getBoolean("$nome.poucaLuz", false),
    )

    private companion object {
        const val FRONTAL = "frontal"
        const val TRASEIRA = "traseira"
        const val BRILHO_INICIAL_FRONTAL = 2 // +1 EV: a do moto g17 sai escura no automático
    }
}
