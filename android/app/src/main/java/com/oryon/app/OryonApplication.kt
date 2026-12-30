package com.oryon.app

import android.app.Application
import com.oryon.app.camera.AjustesGuardados
import com.oryon.app.rede.Identidade
import com.oryon.app.servico.ParadaSozinha
import kotlinx.coroutines.flow.MutableStateFlow

sealed interface Estado {
    data object Parado : Estado
    data object Preparando : Estado
    data object Aguardando : Estado
    data object Transmitindo : Estado

    /** Conectado, mas nada no computador usa a câmera: ela fica desligada até alguém precisar. */
    data object EmEspera : Estado

    /** Outro app pegou a câmera; volta sozinho quando ele soltar. */
    data object CameraOcupada : Estado
    data class Falha(val texto: String) : Estado
}

class OryonApplication : Application() {
    val identidade by lazy { Identidade(this) }

    val ajustes by lazy { AjustesGuardados(this) }

    val paradaSozinha by lazy { ParadaSozinha(this) }

    /** O serviço escreve; a tela só mostra. */
    val estado = MutableStateFlow<Estado>(Estado.Parado)
    val frontal = MutableStateFlow(true)
}
