package com.example

import androidx.core.content.ContextCompat
import org.castrel.CastrelBridge

class Clock : CastrelBridge() {
    override fun call(name: String, data: String) {
        val id = activity().resources.getIdentifier("clock_greeting", "string", activity().packageName)
        ContextCompat.getMainExecutor(activity()).execute { send("${activity().getString(id)} $data") }
    }
}
