package com.rangelreale.highraven.store

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import java.security.GeneralSecurityException
import java.security.KeyStore
import java.security.ProviderException
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/** Where the key is that the tokens are encrypted with. */
interface SealKeys {
    /** Null when there is none, or not any more. */
    fun existing(): SecretKey?

    /** Takes the place of the one there is. */
    fun make(): SecretKey
}

/** The Android Keystore, which never gives the key itself to anybody, this app included. */
class KeystoreKeys(private val alias: String = "highraven.tokens") : SealKeys {
    private val store by lazy { KeyStore.getInstance(PROVIDER).apply { load(null) } }

    override fun existing(): SecretKey? = store.getKey(alias, null) as? SecretKey

    override fun make(): SecretKey {
        val spec = KeyGenParameterSpec
            .Builder(alias, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
            .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
            .setKeySize(256)
            .build()
        return KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, PROVIDER).apply { init(spec) }.generateKey()
    }

    private companion object {
        const val PROVIDER = "AndroidKeyStore"
    }
}

/** Encrypts the tokens with AES-GCM. What was sealed about one thing cannot be opened as if about another. */
class TokenSeal(private val keys: SealKeys) {
    /** Throws a GeneralSecurityException or a ProviderException when the device cannot do it. */
    fun seal(text: String, about: String): ByteArray {
        val key = tried { keys.existing() }
        // A key that the system has lost or broken is replaced: what it sealed is lost either way.
        return key?.let { tried { sealWith(it, text, about) } } ?: sealWith(keys.make(), text, about)
    }

    /** Null when it cannot be opened now: the key is gone, or it was not sealed like this. */
    fun open(sealed: ByteArray, about: String): String? = tried {
        val key = keys.existing()
        if (key == null || sealed.size <= IV_SIZE) return@tried null
        val cipher = Cipher.getInstance(CIPHER)
        cipher.init(Cipher.DECRYPT_MODE, key, GCMParameterSpec(TAG_BITS, sealed, 0, IV_SIZE))
        cipher.updateAAD(about.encodeToByteArray())
        cipher.doFinal(sealed, IV_SIZE, sealed.size - IV_SIZE).decodeToString()
    }

    private fun sealWith(key: SecretKey, text: String, about: String): ByteArray {
        val cipher = Cipher.getInstance(CIPHER)
        cipher.init(Cipher.ENCRYPT_MODE, key) // which makes a new IV itself
        check(cipher.iv.size == IV_SIZE)
        cipher.updateAAD(about.encodeToByteArray())
        return cipher.iv + cipher.doFinal(text.encodeToByteArray())
    }

    private companion object {
        const val CIPHER = "AES/GCM/NoPadding"
        const val IV_SIZE = 12
        const val TAG_BITS = 128
    }
}

// The Keystore also reports with exceptions that are no GeneralSecurityException.
private fun <Value> tried(work: () -> Value?): Value? = try {
    work()
} catch (_: GeneralSecurityException) {
    null
} catch (_: ProviderException) {
    null
}
