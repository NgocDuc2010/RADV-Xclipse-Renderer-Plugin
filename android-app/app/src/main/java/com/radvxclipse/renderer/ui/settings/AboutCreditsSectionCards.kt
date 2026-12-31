package com.radvxclipse.renderer.ui.settings

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.OpenInNew
import androidx.compose.material.icons.rounded.Favorite
import androidx.compose.material.icons.rounded.Info
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.radvxclipse.renderer.BuildConfig
import com.radvxclipse.renderer.R
import com.radvxclipse.renderer.model.OpenSourceCredit
import com.radvxclipse.renderer.model.normalizeGitHubRepoSlug
import com.radvxclipse.renderer.ui.components.ExpressiveSectionCard

@Composable
internal fun AboutSectionCard(
    onOpenUrl: (String) -> Boolean,
    onShowBrowserMissing: () -> Unit,
    modifier: Modifier = Modifier
) {
    val slug = normalizeGitHubRepoSlug(BuildConfig.GITHUB_REPO)
    val hasRepo = slug.isNotEmpty()
    val repoUrl = if (hasRepo) "https://github.com/$slug" else ""
    val openLinkLabel = stringResource(R.string.action_open_project_link)

    ExpressiveSectionCard(
        icon = Icons.Rounded.Info,
        title = stringResource(R.string.settings_about),
        modifier = modifier
    ) {
        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surfaceContainer,
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 14.dp, vertical = 6.dp)
            ) {
                AboutInfoRow(
                    label = stringResource(R.string.label_app_version),
                    value = stringResource(
                        R.string.value_app_version_format,
                        BuildConfig.VERSION_NAME
                    )
                )
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                AboutInfoRow(
                    label = stringResource(R.string.label_github_source),
                    value = if (hasRepo) slug else stringResource(R.string.value_github_unavailable),
                    isLink = hasRepo,
                    clickLabel = openLinkLabel,
                    onClick = if (hasRepo) {
                        {
                            if (!onOpenUrl(repoUrl)) {
                                onShowBrowserMissing()
                            }
                        }
                    } else {
                        null
                    }
                )
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                AboutInfoRow(
                    label = stringResource(R.string.label_license),
                    value = stringResource(R.string.value_license_summary)
                )
            }
        }
    }
}

@Composable
internal fun AcknowledgementsSectionCard(
    credits: List<OpenSourceCredit>,
    onOpenUrl: (String) -> Boolean,
    onShowBrowserMissing: () -> Unit,
    modifier: Modifier = Modifier
) {
    val openLinkLabel = stringResource(R.string.action_open_project_link)

    ExpressiveSectionCard(
        icon = Icons.Rounded.Favorite,
        title = stringResource(R.string.settings_credits),
        subtitle = stringResource(R.string.settings_credits_subtitle),
        modifier = modifier
    ) {
        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surfaceContainer,
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 14.dp, vertical = 4.dp)
            ) {
                credits.forEachIndexed { idx, credit ->
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(12.dp))
                            .clickable(
                                role = Role.Button,
                                onClickLabel = openLinkLabel
                            ) {
                                if (!onOpenUrl(credit.url)) {
                                    onShowBrowserMissing()
                                }
                            }
                            .heightIn(min = 52.dp)
                            .padding(vertical = 10.dp),
                        horizontalArrangement = Arrangement.spacedBy(10.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Column(
                            modifier = Modifier.weight(1f),
                            verticalArrangement = Arrangement.spacedBy(2.dp)
                        ) {
                            Text(
                                text = credit.name,
                                style = MaterialTheme.typography.bodyMedium,
                                fontWeight = FontWeight.SemiBold,
                                color = MaterialTheme.colorScheme.onSurface
                            )
                            Text(
                                text = stringResource(credit.projectResId),
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant
                            )
                        }
                        Icon(
                            imageVector = Icons.AutoMirrored.Rounded.OpenInNew,
                            contentDescription = null,
                            tint = MaterialTheme.colorScheme.primary,
                            modifier = Modifier.size(18.dp)
                        )
                    }
                    if (idx < credits.lastIndex) {
                        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.5f))
                    }
                }
            }
        }
    }
}

@Composable
private fun AboutInfoRow(
    label: String,
    value: String,
    isLink: Boolean = false,
    clickLabel: String? = null,
    onClick: (() -> Unit)? = null
) {
    val rowModifier = if (onClick != null) {
        Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .clickable(role = Role.Button, onClickLabel = clickLabel, onClick = onClick)
            .heightIn(min = 48.dp)
            .padding(vertical = 10.dp)
    } else {
        Modifier
            .fillMaxWidth()
            .heightIn(min = 48.dp)
            .padding(vertical = 10.dp)
    }

    Row(
        modifier = rowModifier,
        horizontalArrangement = Arrangement.spacedBy(10.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Column(
            modifier = Modifier.weight(1f),
            verticalArrangement = Arrangement.spacedBy(2.dp)
        ) {
            Text(
                text = label,
                style = MaterialTheme.typography.labelMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            Text(
                text = value,
                style = MaterialTheme.typography.bodyMedium,
                fontWeight = FontWeight.SemiBold,
                color = if (isLink) {
                    MaterialTheme.colorScheme.primary
                } else {
                    MaterialTheme.colorScheme.onSurface
                }
            )
        }
        if (isLink) {
            Icon(
                imageVector = Icons.AutoMirrored.Rounded.OpenInNew,
                contentDescription = null,
                tint = MaterialTheme.colorScheme.primary,
                modifier = Modifier.size(18.dp)
            )
        }
    }
}
