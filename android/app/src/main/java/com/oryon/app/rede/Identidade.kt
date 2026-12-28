package com.oryon.app.rede

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import androidx.core.content.edit
import java.security.KeyPairGenerator
import java.security.KeyStore
import java.security.MessageDigest
import javax.net.ssl.KeyManagerFactory
import javax.net.ssl.SSLContext

/** Certificado deste aparelho (a chave não sai do cofre do Android) e o código de pareamento. */
class Identidade(contexto: Context) {
    private val guardado = contexto.getSharedPreferences("identidade", Context.MODE_PRIVATE)

    val codigo: String
        @Synchronized get() = guardado.getString("codigo", null) ?: novoCodigo()

    @Synchronized
    fun novoCodigo(): String = Codigo.gerar().also { guardado.edit(commit = true) { putString("codigo", it) } }

    /** Passa a usar o código que o PC mostrou no QR. */
    @Synchronized
    fun adotar(codigo: String) = guardado.edit(commit = true) { putString("codigo", codigo) }

    /** Demora na primeira vez: chame fora da tela. */
    @Synchronized
    fun abrir(): Pair<SSLContext, Autenticacao> {
        val cofre = KeyStore.getInstance(COFRE).apply { load(null) }
        if (!cofre.containsAlias(NOME)) {
            KeyPairGenerator.getInstance(KeyProperties.KEY_ALGORITHM_EC, COFRE).apply {
                initialize(
                    KeyGenParameterSpec.Builder(NOME, KeyProperties.PURPOSE_SIGN)
                        // NONE: o TLS do Android calcula o resumo e só pede a assinatura
                        .setDigests(KeyProperties.DIGEST_NONE, KeyProperties.DIGEST_SHA256)
                        .build()
                )
            }.generateKeyPair()
        }
        val chaves = KeyManagerFactory.getInstance(KeyManagerFactory.getDefaultAlgorithm()).apply { init(cofre, null) }
        val tls = SSLContext.getInstance("TLSv1.3").apply { init(chaves.keyManagers, null, null) }
        val resumo = MessageDigest.getInstance("SHA-256").digest(cofre.getCertificate(NOME).encoded)
        return tls to Autenticacao(Codigo.segredo(codigo), resumo)
    }

    private companion object {
        const val COFRE = "AndroidKeyStore"
        const val NOME = "oryon"
    }
}
