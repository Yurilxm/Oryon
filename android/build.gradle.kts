buildscript {
    dependencies {
        // O AGP 9 já traz o Kotlin; isto fixa a versão, que precisa ser a do plugin abaixo
        classpath("org.jetbrains.kotlin:kotlin-gradle-plugin:2.4.21")
    }
}

plugins {
    // Mesmas versões do Veto: um só cache em ~/.gradle
    id("com.android.application") version "9.2.1" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.4.21" apply false
}
