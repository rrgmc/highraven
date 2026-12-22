package com.rangelreale.highraven.ui

import android.content.Context
import android.util.Size
import androidx.camera.compose.CameraXViewfinder
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.core.Preview
import androidx.camera.core.SurfaceRequest
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.lifecycle.awaitInstance
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.PairingLink
import com.rangelreale.highraven.meaning.ReadLink
import com.rangelreale.highraven.meaning.readPairingLink
import com.rangelreale.highraven.scan.QrReader
import java.util.concurrent.Executors
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.launch

/** The camera, which runs only while this shows, and no picture of which is kept. */
@Composable
internal fun ScanScreen(onRead: (PairingLink) -> Unit, onBack: () -> Unit) {
    val context = LocalContext.current
    val owner = LocalLifecycleOwner.current
    var surface by remember { mutableStateOf<SurfaceRequest?>(null) }
    var hint by remember { mutableStateOf<Int?>(null) }
    val read by rememberUpdatedState(onRead)
    var isDone by remember { mutableStateOf(false) }
    LaunchedEffect(owner) {
        try {
            showCamera(context, owner, { surface = it }) { text ->
                if (isDone) return@showCamera
                when (val link = readPairingLink(text)) {
                    is ReadLink.Read -> {
                        isDone = true
                        read(link.link)
                    }
                    ReadLink.NotALink -> hint = R.string.scan_not_a_link
                    ReadLink.OtherVersion -> hint = R.string.scan_other_version
                }
            }
        } catch (_: NoCamera) {
            hint = R.string.scan_no_camera
        }
    }
    KeepScreenOn()
    Page(stringResource(R.string.scan_title), onBack) { modifier ->
        Box(modifier.fillMaxSize().background(Color.Black)) {
            surface?.let { CameraXViewfinder(it, Modifier.fillMaxSize()) }
            Text(
                stringResource(hint ?: R.string.scan_text),
                modifier = Modifier.align(Alignment.BottomCenter).fillMaxWidth()
                    .background(MaterialTheme.colorScheme.surface.copy(alpha = 0.9f)).padding(24.dp)
                    .semantics { liveRegion = LiveRegionMode.Polite },
                color = MaterialTheme.colorScheme.onSurface,
                style = MaterialTheme.typography.bodyLarge,
                textAlign = TextAlign.Center,
            )
        }
    }
}

private class NoCamera(cause: Exception) : Exception(cause)

/** Runs the camera until the coroutine ends. [onText] gets the text of each code that is seen. */
private suspend fun showCamera(
    context: Context,
    owner: LifecycleOwner,
    onSurface: (SurfaceRequest) -> Unit,
    onText: (String) -> Unit,
): Nothing = kotlinx.coroutines.coroutineScope {
    val provider = try {
        ProcessCameraProvider.awaitInstance(context)
    } catch (error: Exception) { // of the camera's own kinds, one for each way that it can fail
        throw NoCamera(error)
    }
    val reading = Executors.newSingleThreadExecutor()
    try {
        val preview = Preview.Builder().build().apply { setSurfaceProvider(onSurface) }
        val analysis = ImageAnalysis.Builder()
            .setResolutionSelector(
                ResolutionSelector.Builder()
                    .setResolutionStrategy(
                        ResolutionStrategy(Size(1280, 720), ResolutionStrategy.FALLBACK_RULE_CLOSEST_HIGHER_THEN_LOWER),
                    )
                    .build(),
            )
            .setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST)
            .build()
        analysis.setAnalyzer(reading, analyzer(this, onText))
        try {
            provider.unbindAll()
            provider.bindToLifecycle(owner, CameraSelector.DEFAULT_BACK_CAMERA, preview, analysis)
        } catch (error: IllegalArgumentException) { // no such camera
            throw NoCamera(error)
        }
        awaitCancellation()
    } finally {
        provider.unbindAll()
        reading.shutdown()
    }
}

private fun analyzer(scope: CoroutineScope, onText: (String) -> Unit): ImageAnalysis.Analyzer {
    val reader = QrReader()
    return ImageAnalysis.Analyzer { picture: ImageProxy ->
        picture.use {
            val plane = it.planes[0] // the light, without the colours
            val light = ByteArray(plane.buffer.remaining()).also(plane.buffer::get)
            // The last row can end early.
            val whole = if (light.size < plane.rowStride * it.height) light.copyOf(plane.rowStride * it.height) else light
            reader.read(whole, plane.rowStride, it.width, it.height)?.let { text -> scope.launch { onText(text) } }
        }
    }
}
