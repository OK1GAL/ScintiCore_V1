package com.ok1gal.scinticore

import android.content.Context
import android.os.Environment
import java.io.File
import java.io.FileOutputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import android.net.Uri
import androidx.documentfile.provider.DocumentFile

class LoggingManager(private val context: Context) {

    private val prefs = context.getSharedPreferences("scinticore_prefs", Context.MODE_PRIVATE)

    fun setExportDirectory(uri: Uri) {
        prefs.edit().putString("export_uri", uri.toString()).apply()
    }

    fun getExportDirectory(): Uri? {
        val uriString = prefs.getString("export_uri", null)
        return if (uriString != null) Uri.parse(uriString) else null
    }

    fun exportToCSV(logs: List<LogEntryEntity>, customUri: Uri? = null, customFileName: String? = null): File? {
        val fileTimestamp = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
        val fileName = customFileName ?: "scinticore_log_$fileTimestamp.csv"
        val datetimeFormat = SimpleDateFormat("d.M.yyyy H:mm:ss", Locale.US)

        if (customUri != null) {
            try {
                val directory = DocumentFile.fromTreeUri(context, customUri)
                val file = directory?.createFile("text/csv", fileName)
                if (file != null) {
                    context.contentResolver.openOutputStream(file.uri)?.use { out ->
                        val header = "lat;lng;timestamp;datetime;cps;dose;accuracy;comment\n"
                        out.write(header.toByteArray(Charsets.UTF_8))
                        logs.forEach { log ->
                            val datetime = datetimeFormat.format(Date(log.timestamp))
                            val line = "${log.latitude};${log.longitude};${log.timestamp / 1000};$datetime;${log.cps};${log.doseRate};${log.accuracy ?: ""};${log.comment ?: ""}\n"
                            out.write(line.toByteArray(Charsets.UTF_8))
                        }
                    }
                    return null // Success
                }
            } catch (e: Exception) {
                e.printStackTrace()
            }
        }

        // Fallback to Documents folder
        val file = File(context.getExternalFilesDir(Environment.DIRECTORY_DOCUMENTS), fileName)
        return try {
            FileOutputStream(file).use { out ->
                val header = "lat;lng;timestamp;datetime;cps;dose;accuracy;comment\n"
                out.write(header.toByteArray(Charsets.UTF_8))
                logs.forEach { log ->
                    val datetime = datetimeFormat.format(Date(log.timestamp))
                    val line = "${log.latitude};${log.longitude};${log.timestamp / 1000};$datetime;${log.cps};${log.doseRate};${log.accuracy ?: ""};${log.comment ?: ""}\n"
                    out.write(line.toByteArray(Charsets.UTF_8))
                }
            }
            file
        } catch (e: Exception) {
            e.printStackTrace()
            null
        }
    }

    fun exportToGPX(history: List<MapMarker>): File? {
        val timestamp = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
        val fileName = "scinticore_log_$timestamp.gpx"
        val file = File(context.getExternalFilesDir(Environment.DIRECTORY_DOCUMENTS), fileName)

        val gpxHeader = """
            <?xml version="1.0" encoding="UTF-8"?>
            <gpx version="1.1" creator="ScintiCore" xmlns="http://www.topografix.com/GPX/1/1">
              <trk>
                <name>Radiation Survey $timestamp</name>
                <trkseg>
        """.trimIndent()

        val gpxFooter = """
                </trkseg>
              </trk>
            </gpx>
        """.trimIndent()

        return try {
            FileOutputStream(file).use { out ->
                out.write(gpxHeader.toByteArray())
                history.forEach { marker ->
                    val point = """
                      <trkpt lat="${marker.latitude}" lon="${marker.longitude}">
                        <extensions>
                          <dose>${marker.doseRate}</dose>
                          <cps>${marker.cps}</cps>
                        </extensions>
                      </trkpt>
                    """.trimIndent()
                    out.write(point.toByteArray())
                }
                out.write(gpxFooter.toByteArray())
            }
            file
        } catch (e: Exception) {
            e.printStackTrace()
            null
        }
    }
}
