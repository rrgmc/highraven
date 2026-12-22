package com.rangelreale.highraven

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import com.rangelreale.highraven.ui.HighRavenTheme
import com.rangelreale.highraven.ui.Shell

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            HighRavenTheme { Shell() }
        }
    }
}
