package com.oryon.app.camera

/** Contas do vídeo que dá para testar sem aparelho. */
object H264 {
    private const val SPS = 7

    /** Todo quadro-chave leva SPS e PPS: o PC pode começar a decodificar por qualquer um. */
    fun comCabecalho(cabecalho: ByteArray, quadro: ByteArray): ByteArray =
        if (cabecalho.isEmpty() || temSps(quadro)) quadro else cabecalho + quadro

    fun temSps(dados: ByteArray): Boolean {
        var i = 0
        while (i + 3 < dados.size) {
            if (dados[i].toInt() == 0 && dados[i + 1].toInt() == 0 && dados[i + 2].toInt() == 1) {
                when (dados[i + 3].toInt() and 0x1F) {
                    SPS -> return true
                    1, 5 -> return false // já é imagem: o cabeçalho viria antes
                }
                i += 3
            } else {
                i++
            }
        }
        return false
    }

    /**
     * Alguns aparelhos marcam a captura com o relógio que conta o tempo dormindo, outros não.
     * Escolhe o que dá uma idade plausível e devolve o instante no relógio monotônico, ou null se nenhum serve.
     */
    fun capturaNoRelogio(marcaUs: Long, monotonicoUs: Long, desdeOBootUs: Long): Long? {
        val idade = listOf(monotonicoUs - marcaUs, desdeOBootUs - marcaUs)
            .filter { it in -FOLGA_US..IDADE_MAXIMA_US }
            .minOrNull() ?: return null
        return monotonicoUs - idade.coerceAtLeast(0)
    }

    private const val FOLGA_US = 5_000L
    private const val IDADE_MAXIMA_US = 2_000_000L
}
