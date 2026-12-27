package com.rangelreale.highraven

import com.rangelreale.highraven.meaning.AttentionChoices
import com.rangelreale.highraven.meaning.jsonObjectOf

/** What `GET /attention` answers in the tests, with levels and switches that no version of the app knows. */
const val SAMPLE_ATTENTION = """
    {"levels": [
       {"id": "first", "name": "Priority", "about": "Always notifies.", "icon": "lucide:bell-ring"},
       {"id": "usual", "name": "Normal", "about": "As your settings say.", "icon": "lucide:bell", "default": true},
       {"id": "held", "name": "On Hold", "about": "Waits for something outside.", "icon": "lucide:circle-pause"},
       {"id": "quiet", "name": "Muted", "about": "Never counts.", "icon": "lucide:bell-off"},
       {"id": "later_on", "name": "Later On", "about": "A level of a newer collector.", "icon": "later:thing"}],
     "switches": [
       {"id": "endless", "name": "Ongoing", "about": "Work without an end.", "icon": "lucide:infinity"},
       {"id": "starred", "name": "Starred", "about": "A switch of a newer collector."},
       {"id": "favorite", "name": "Favorite", "about": "Easy to find.", "icon": "lucide:star"}]}
"""

val sampleAttention = AttentionChoices.fromJson(checkNotNull(jsonObjectOf(SAMPLE_ATTENTION)))
