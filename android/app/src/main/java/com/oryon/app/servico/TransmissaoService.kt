package com.oryon.app.servico

import android.Manifest
import android.annotation.SuppressLint
import android.app.AlarmManager
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.net.wifi.WifiManager
import android.os.PowerManager
import android.os.SystemClock
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat
import androidx.lifecycle.LifecycleService
import androidx.lifecycle.lifecycleScope
import com.oryon.app.Estado
import com.oryon.app.OryonApplication
import com.oryon.app.R
import com.oryon.app.camera.Captura
import com.oryon.app.camera.Codificador
import com.oryon.app.camera.Formato
import com.oryon.app.rede.Codigo
import com.oryon.app.rede.Procura
import com.oryon.app.rede.Protocolo
import com.oryon.app.rede.Servidor
import com.oryon.app.rede.Sessao
import com.oryon.app.ui.MainActivity
import java.io.IOException
import java.util.concurrent.Executors
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * Mantém a transmissão com a tela apagada. A câmera só liga com um PC autenticado do outro lado.
 */
class TransmissaoService : LifecycleService(), Servidor.Ouvinte {
    private val app get() = application as OryonApplication
    private val avisos = Executors.newSingleThreadExecutor() // CONFIG sai em ordem e fora da tela
    private val avisador get() = getSystemService(NotificationManager::class.java)
    private lateinit var captura: Captura
    private lateinit var acordado: PowerManager.WakeLock
    private lateinit var wifi: WifiManager.WifiLock
    private var servidor: Servidor? = null
    private var procura: Procura? = null
    private var ligando: Job? = null
    private var formato: Formato? = null
    private var cameraLigada = false
    private var ociosoDesde: Long? = null // no relógio que anda com o celular dormindo
    private var lembrete: Job? = null

    @Volatile
    private var sessao: Sessao? = null

    @Volatile
    private var ocupada = false

    /** O PC avisou que nada usa a câmera. */
    @Volatile
    private var emEspera = false

    override fun onCreate() {
        super.onCreate()
        captura = Captura(this, this, ::aoFormato, ::aoQuadro, ::aoPerderCamera, ::aoFalharCamera)
        acordado = getSystemService(PowerManager::class.java)
            .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "oryon:transmissao").apply { setReferenceCounted(false) }
        wifi = applicationContext.getSystemService(WifiManager::class.java)
            .createWifiLock(WifiManager.WIFI_MODE_FULL_LOW_LATENCY, "oryon:transmissao").apply { setReferenceCounted(false) }
        lifecycleScope.launch {
            app.ajustes.estado.collect {
                if (cameraLigada && !captura.ajustar(it.da(app.frontal.value))) ligarCamera()
            }
        }
        lifecycleScope.launch { app.paradaSozinha.minutos.collect { agendarParada() } }
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        super.onStartCommand(intent, flags, startId)
        when (intent?.action) {
            INICIAR -> iniciar()
            TROCAR -> {
                app.frontal.value = !app.frontal.value
                if (sessao != null && !emEspera) ligarCamera()
            }
            SEM_USO -> pararSeOcioso()
            else -> stopSelf()
        }
        return START_NOT_STICKY
    }

    private fun iniciar() {
        if (servidor != null || app.estado.value == Estado.Preparando) return
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            return falhar("Falta a permissão da câmera")
        }
        try {
            ServiceCompat.startForeground(
                this, AVISO, notificacao("Aguardando o computador"), ServiceInfo.FOREGROUND_SERVICE_TYPE_CAMERA
            )
        } catch (e: RuntimeException) { // o Android recusa se o app saiu da tela
            Log.e(TAG, "Sem primeiro plano", e)
            return falhar("Abra o Oryon e toque em Iniciar de novo")
        }
        app.estado.value = Estado.Preparando
        avisador.cancel(AVISO_PAROU)
        lifecycleScope.launch {
            try {
                servidor = withContext(Dispatchers.IO) {
                    val (tls, autenticacao) = app.identidade.abrir()
                    Servidor(tls, autenticacao, this@TransmissaoService)
                }
                mostrar(Estado.Aguardando)
                comecarOcio()
                servidor?.iniciar()
                procura = try {
                    Procura(Codigo.segredo(app.identidade.codigo)).also { it.iniciar() }
                } catch (e: IOException) { // dá para conectar pelo endereço
                    Log.w(TAG, "Sem procura na rede", e)
                    null
                }
            } catch (e: IOException) {
                falhar("A porta ${Protocolo.PORTA} está ocupada")
            } catch (e: java.security.GeneralSecurityException) {
                Log.e(TAG, "Certificado", e)
                falhar("O celular não conseguiu criar o certificado")
            }
        }
    }

    // Servidor.Ouvinte: chamados pelas threads da rede

    @SuppressLint("WakelockTimeout") // vale enquanto transmite; solto em aoDesconectar e onDestroy
    override fun aoConectar(sessao: Sessao) {
        this.sessao = sessao
        lifecycleScope.launch {
            if (this@TransmissaoService.sessao !== sessao) return@launch
            acordado.acquire()
            transmitir()
        }
    }

    override fun aoPedirChave(sessao: Sessao) {
        lifecycleScope.launch { captura.pedirChave() }
    }

    override fun aoMudarUso(sessao: Sessao, emUso: Boolean) {
        lifecycleScope.launch {
            if (this@TransmissaoService.sessao !== sessao || servidor == null || emEspera != emUso) return@launch
            if (emUso) transmitir() else descansar(sessao)
        }
    }

    override fun aoDesconectar(sessao: Sessao) {
        if (this.sessao === sessao) this.sessao = null
        lifecycleScope.launch {
            if (this@TransmissaoService.sessao != null || servidor == null) return@launch
            desligarCamera()
            soltar()
            emEspera = false
            when (app.estado.value) {
                Estado.Transmitindo, Estado.CameraOcupada, Estado.EmEspera -> {
                    mostrar(Estado.Aguardando)
                    comecarOcio()
                }
                else -> Unit
            }
        }
    }

    private fun transmitir() {
        emEspera = false
        terminarOcio()
        wifi.acquire()
        mostrar(Estado.Transmitindo)
        lembrar()
        ligarCamera()
    }

    /** Câmera e codificador são quase todo o gasto. A conexão fica, para o vídeo voltar logo. */
    private fun descansar(destino: Sessao) {
        emEspera = true
        desligarCamera()
        if (wifi.isHeld) wifi.release()
        avisarPausa(destino)
        mostrar(Estado.EmEspera)
        comecarOcio()
    }

    private fun comecarOcio() {
        if (ociosoDesde == null) ociosoDesde = SystemClock.elapsedRealtime()
        agendarParada()
    }

    private fun terminarOcio() {
        ociosoDesde = null
        agendarParada()
    }

    /** Alarme em vez de espera: esperando o PC, o celular dorme, e uma espera comum pararia de contar. */
    private fun agendarParada() {
        val alarmes = getSystemService(AlarmManager::class.java)
        val parada = PendingIntent.getService(this, 2, intencao(this, SEM_USO), PendingIntent.FLAG_IMMUTABLE)
        alarmes.cancel(parada)
        val prazo = ociosoDesde?.let { Ociosidade.prazo(it, app.paradaSozinha.minutos.value) } ?: return
        alarmes.setAndAllowWhileIdle(AlarmManager.ELAPSED_REALTIME_WAKEUP, prazo, parada)
    }

    private fun pararSeOcioso() {
        if (servidor == null) { // alarme que sobrou de um serviço já encerrado
            if (app.estado.value != Estado.Preparando) stopSelf()
            return
        }
        val minutos = app.paradaSozinha.minutos.value
        val prazo = ociosoDesde?.let { Ociosidade.prazo(it, minutos) } ?: return
        if (sessao != null && !emEspera) return // o PC acabou de conectar
        if (SystemClock.elapsedRealtime() < prazo) return agendarParada()
        Log.i(TAG, "Parado depois de $minutos min sem uso")
        avisar(AVISO_PAROU, "O Oryon parou sozinho", "Ficou ${Ociosidade.legivel(minutos)} sem uso. Para usar de novo, abra e toque em Iniciar.")
        stopSelf()
    }

    /** O celular não sabe se a chamada acabou, então só lembra: parar poderia cortar uma reunião. */
    private fun lembrar() {
        if (lembrete?.isActive == true) return
        lembrete = lifecycleScope.launch {
            var horas = 0
            while (true) {
                delay(LEMBRAR_A_CADA_MS)
                horas++
                avisar(AVISO_LEMBRETE, "Câmera ligada há $horas h", "Se não está usando, toque em Parar para poupar bateria.", comParar = true)
            }
        }
    }

    private fun esquecerLembrete() {
        lembrete?.cancel()
        lembrete = null
        avisador.cancel(AVISO_LEMBRETE)
    }

    private fun ligarCamera() {
        ligando?.cancel()
        formato = null
        cameraLigada = true
        ligando = lifecycleScope.launch { captura.ligar(app.frontal.value, app.ajustes.estado.value.da(app.frontal.value)) }
    }

    private fun desligarCamera() {
        ligando?.cancel()
        cameraLigada = false
        ocupada = false
        captura.desligar()
        esquecerLembrete()
    }

    private fun aoFormato(novo: Formato) {
        if (novo == formato) return
        formato = novo
        val destino = sessao ?: return
        avisos.execute {
            try {
                destino.enviar(
                    Protocolo.CONFIG,
                    Protocolo.config(novo.largura, novo.altura, Codificador.FPS, novo.rotacao, novo.frontal)
                )
            } catch (e: IOException) {
                Log.i(TAG, "Formato não enviado: ${e.message}")
            }
        }
    }

    private fun aoQuadro(quadro: com.oryon.app.rede.Quadro) {
        if (emEspera) return // sobra do codificador, que ainda está parando
        if (ocupada) {
            ocupada = false
            lifecycleScope.launch { if (app.estado.value == Estado.CameraOcupada) mostrar(Estado.Transmitindo) }
        }
        if (sessao?.fila?.entrar(quadro) == true) lifecycleScope.launch { captura.pedirChave() }
    }

    /** A conexão continua: só o vídeo espera o outro app soltar a câmera. */
    private fun aoPerderCamera() {
        val destino = sessao ?: return
        ocupada = true
        if (app.estado.value != Estado.CameraOcupada) mostrar(Estado.CameraOcupada)
        avisarPausa(destino)
        formato = null
        val frontal = app.frontal.value
        ligando?.cancel()
        ligando = lifecycleScope.launch {
            delay(1000) // a troca de dono leva um instante, e nele a câmera parece livre
            captura.esperarLivre(frontal)
            captura.ligar(frontal, app.ajustes.estado.value.da(frontal))
        }
    }

    private fun avisarPausa(destino: Sessao) = avisos.execute {
        try {
            destino.enviar(Protocolo.PAUSA, ByteArray(0))
        } catch (e: IOException) {
            Log.i(TAG, "Pausa não enviada: ${e.message}")
        }
    }

    private fun aoFalharCamera(texto: String) {
        Log.w(TAG, texto)
        sessao?.encerrar(Protocolo.FIM_SEM_CAMERA)
        falhar(texto)
    }

    private fun falhar(texto: String) {
        app.estado.value = Estado.Falha(texto)
        stopSelf()
    }

    private fun mostrar(estado: Estado) {
        app.estado.value = estado
        val texto = when (estado) {
            Estado.Transmitindo -> "Câmera ligada: transmitindo para o computador"
            Estado.CameraOcupada -> "Outro app está usando a câmera"
            Estado.EmEspera -> "Conectado, com a câmera desligada: nenhum app do computador está usando"
            else -> "Aguardando o computador"
        }
        avisador.notify(AVISO, notificacao(texto))
    }

    private fun notificacao(texto: String): Notification {
        avisador.createNotificationChannel(NotificationChannel(CANAL, "Transmissão", NotificationManager.IMPORTANCE_LOW))
        return NotificationCompat.Builder(this, CANAL)
            .setSmallIcon(R.drawable.ic_camera)
            .setContentTitle("Oryon")
            .setContentText(texto)
            .setContentIntent(abrir())
            .setOngoing(true)
            .setForegroundServiceBehavior(NotificationCompat.FOREGROUND_SERVICE_IMMEDIATE)
            .addAction(0, "Parar", parar())
            .build()
    }

    /** Outro canal, com som: estes a pessoa precisa notar. */
    private fun avisar(id: Int, titulo: String, texto: String, comParar: Boolean = false) {
        avisador.createNotificationChannel(NotificationChannel(CANAL_LEMBRETES, "Lembretes", NotificationManager.IMPORTANCE_DEFAULT))
        val aviso = NotificationCompat.Builder(this, CANAL_LEMBRETES)
            .setSmallIcon(R.drawable.ic_camera)
            .setContentTitle(titulo)
            .setContentText(texto)
            .setStyle(NotificationCompat.BigTextStyle().bigText(texto))
            .setContentIntent(abrir())
            .setAutoCancel(true)
        if (comParar) aviso.addAction(0, "Parar", parar())
        avisador.notify(id, aviso.build())
    }

    private fun abrir() =
        PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)

    private fun parar() = PendingIntent.getService(this, 1, intencao(this, PARAR), PendingIntent.FLAG_IMMUTABLE)

    private fun soltar() {
        if (acordado.isHeld) acordado.release()
        if (wifi.isHeld) wifi.release()
    }

    override fun onDestroy() {
        procura?.parar()
        servidor?.parar()
        servidor = null
        sessao = null
        terminarOcio()
        desligarCamera()
        soltar()
        captura.encerrar()
        avisos.shutdown()
        if (app.estado.value !is Estado.Falha) app.estado.value = Estado.Parado
        super.onDestroy()
    }

    companion object {
        private const val TAG = "OryonServico"
        private const val CANAL = "transmissao"
        private const val CANAL_LEMBRETES = "lembretes"
        private const val AVISO = 1
        private const val AVISO_PAROU = 2
        private const val AVISO_LEMBRETE = 3
        private const val LEMBRAR_A_CADA_MS = 3_600_000L
        private const val SEM_USO = "sem-uso"
        const val INICIAR = "iniciar"
        const val PARAR = "parar"
        const val TROCAR = "trocar"

        fun intencao(contexto: Context, acao: String): Intent =
            Intent(contexto, TransmissaoService::class.java).setAction(acao)
    }
}
