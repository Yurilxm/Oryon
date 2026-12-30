package com.oryon.app.servico

import android.content.Context
import androidx.core.content.edit
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/** Quanto tempo o Oryon espera, com a câmera desligada, antes de parar sozinho. Conta pura, para testar sem celular. */
object Ociosidade {
    const val NUNCA = 0
    const val PADRAO = 30
    val OPCOES = listOf(15, PADRAO, 60, NUNCA)

    fun valida(minutos: Int) = if (minutos in OPCOES) minutos else PADRAO

    /** @return o instante de parar, no mesmo relógio de [desdeMs], ou null se é para esperar sempre */
    fun prazo(desdeMs: Long, minutos: Int): Long? = if (minutos == NUNCA) null else desdeMs + minutos * 60_000L

    fun legivel(minutos: Int) = when {
        minutos == NUNCA -> "Nunca"
        minutos % 60 == 0 -> "${minutos / 60} h"
        else -> "$minutos min"
    }
}

/** Guarda a escolha da pessoa, em minutos. Use na thread principal. */
class ParadaSozinha(contexto: Context) {
    private val dados = contexto.getSharedPreferences("servico", Context.MODE_PRIVATE)
    private val atual = MutableStateFlow(Ociosidade.valida(dados.getInt(NOME, Ociosidade.PADRAO)))
    val minutos: StateFlow<Int> = atual

    fun mudar(novo: Int) {
        atual.value = Ociosidade.valida(novo)
        dados.edit { putInt(NOME, atual.value) }
    }

    private companion object {
        const val NOME = "pararSemUso"
    }
}
