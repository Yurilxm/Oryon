package com.oryon.app.ui

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.content.ContextCompat
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.oryon.app.OryonApplication
import com.oryon.app.servico.TransmissaoService
import java.net.Inet4Address

class MainActivity : ComponentActivity() {
    private val app get() = application as OryonApplication
    private var endereco by mutableStateOf<String?>(null)
    private var codigo by mutableStateOf("")
    private var cameraNegada by mutableStateOf(false)
    private var lendoQr by mutableStateOf(false)
    private var depoisDePermitir: () -> Unit = {}

    private val permissoes = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        // Sem a notificação ainda funciona; sem a câmera, não
        cameraNegada = !temCamera()
        if (!cameraNegada) depoisDePermitir()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge(SystemBarStyle.dark(0), SystemBarStyle.dark(0))
        codigo = app.identidade.codigo
        setContent {
            val estado by app.estado.collectAsStateWithLifecycle()
            val frontal by app.frontal.collectAsStateWithLifecycle()
            val ajustes by app.ajustes.estado.collectAsStateWithLifecycle()
            val paradaMinutos by app.paradaSozinha.minutos.collectAsStateWithLifecycle()
            if (lendoQr) {
                LeitorDeQr(aoLer = ::parear, aoVoltar = { lendoQr = false })
                return@setContent
            }
            TelaPrincipal(
                estado = estado,
                frontal = frontal,
                ajuste = ajustes.da(frontal),
                endereco = endereco,
                codigo = codigo,
                paradaMinutos = paradaMinutos,
                cameraNegada = cameraNegada,
                aoIniciar = { pedir { comandar(TransmissaoService.INICIAR) } },
                aoParear = { pedir { lendoQr = true } },
                aoParar = { comandar(TransmissaoService.PARAR) },
                aoTrocar = { if (estado.ativo) comandar(TransmissaoService.TROCAR) else app.frontal.value = !frontal },
                aoAjustar = { app.ajustes.mudar(frontal, it) },
                aoMudarParada = app.paradaSozinha::mudar,
                aoNovoCodigo = { codigo = app.identidade.novoCodigo() },
                aoAbrirAjustes = {
                    startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", packageName, null)))
                },
            )
        }
    }

    override fun onResume() {
        super.onResume()
        endereco = enderecoNoWifi()
        if (temCamera()) cameraNegada = false
    }

    private fun temCamera() =
        ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED

    private fun parear(novo: String) {
        app.identidade.adotar(novo)
        codigo = novo
        lendoQr = false
        comandar(TransmissaoService.INICIAR)
    }

    private fun pedir(depois: () -> Unit) {
        depoisDePermitir = depois
        endereco = enderecoNoWifi()
        val pedir = buildList {
            add(Manifest.permission.CAMERA)
            if (Build.VERSION.SDK_INT >= 33) add(Manifest.permission.POST_NOTIFICATIONS)
        }
        permissoes.launch(pedir.toTypedArray())
    }

    private fun comandar(acao: String) {
        val intencao = TransmissaoService.intencao(this, acao)
        if (acao == TransmissaoService.INICIAR) ContextCompat.startForegroundService(this, intencao) else startService(intencao)
    }

    /** O do Wi-Fi, mesmo com uma VPN ligada, que seria a rede padrão. */
    @Suppress("DEPRECATION") // allNetworks: a alternativa é um ouvinte permanente
    private fun enderecoNoWifi(): String? {
        val redes = getSystemService(ConnectivityManager::class.java)
        return redes.allNetworks.firstNotNullOfOrNull { rede ->
            val tipo = redes.getNetworkCapabilities(rede) ?: return@firstNotNullOfOrNull null
            if (!tipo.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) || tipo.hasTransport(NetworkCapabilities.TRANSPORT_VPN)) {
                return@firstNotNullOfOrNull null
            }
            redes.getLinkProperties(rede)?.linkAddresses?.map { it.address }?.firstOrNull { it is Inet4Address }?.hostAddress
        }
    }
}
