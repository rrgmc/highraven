package com.rangelreale.highraven.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.res.stringResource
import com.rangelreale.highraven.R
import com.rangelreale.highraven.store.TextSize

/** The choice of the text size. It names the system's too, so that one can compare. */
@Composable
internal fun TextSizeRow(percent: Int?, systemPercent: Int, onChoose: (Int?) -> Unit) = ChoiceRow(
    stringResource(R.string.text_size),
    TextSize.CHOICES,
    percent,
    textOf = { if (it == null) stringResource(R.string.text_size_system, systemPercent) else stringResource(R.string.percent, it) },
    titleStyle = MaterialTheme.typography.titleMedium, // as the lines around it
    onChoose = onChoose,
)
