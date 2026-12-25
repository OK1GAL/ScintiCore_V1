package com.ok1gal.scinticore

import android.content.Context
import androidx.room.*
import kotlinx.coroutines.flow.Flow

@Entity(tableName = "paths")
data class PathEntity(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    val name: String,
    val startTime: Long = System.currentTimeMillis(),
    val isRecording: Boolean = true
)

@Entity(
    tableName = "logs",
    foreignKeys = [ForeignKey(
        entity = PathEntity::class,
        parentColumns = ["id"],
        childColumns = ["pathId"],
        onDelete = ForeignKey.CASCADE
    )],
    indices = [Index("pathId")]
)
data class LogEntryEntity(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    val pathId: Long,
    val timestamp: Long = System.currentTimeMillis(),
    val latitude: Double? = null,
    val longitude: Double? = null,
    val doseRate: Float,
    val cps: Int,
    val accuracy: Int? = null,
    val comment: String? = null
)

@Dao
interface DetectorDao {
    @Insert
    suspend fun insertPath(path: PathEntity): Long

    @Update
    suspend fun updatePath(path: PathEntity)

    @Query("SELECT * FROM paths ORDER BY startTime DESC")
    fun getAllPaths(): Flow<List<PathEntity>>

    @Query("SELECT * FROM paths WHERE isRecording = 1 LIMIT 1")
    suspend fun getActivePath(): PathEntity?

    @Insert
    suspend fun insertLog(log: LogEntryEntity)

    @Query("SELECT * FROM logs WHERE pathId = :pathId ORDER BY timestamp ASC")
    fun getLogsForPath(pathId: Long): Flow<List<LogEntryEntity>>

    @Query("SELECT * FROM logs WHERE pathId = :pathId ORDER BY timestamp ASC")
    suspend fun getLogsForPathSync(pathId: Long): List<LogEntryEntity>

    @Query("DELETE FROM paths WHERE id = :pathId")
    suspend fun deletePath(pathId: Long)

    @Query("SELECT * FROM logs WHERE pathId = :pathId ORDER BY timestamp DESC LIMIT 1")
    fun getLastLogForPath(pathId: Long): Flow<LogEntryEntity?>

    @Query("UPDATE paths SET isRecording = 0 WHERE isRecording = 1")
    suspend fun deactivateAllPaths()

    @Query("UPDATE paths SET isRecording = 1 WHERE id = :pathId")
    suspend fun activatePath(pathId: Long)

    @Query("SELECT COUNT(*) FROM logs WHERE pathId = :pathId")
    fun getLogCountForPath(pathId: Long): Flow<Int>

    @Delete
    suspend fun deleteLog(log: LogEntryEntity)
}

@Database(entities = [PathEntity::class, LogEntryEntity::class], version = 3)
abstract class AppDatabase : RoomDatabase() {
    abstract fun detectorDao(): DetectorDao

    companion object {
        @Volatile
        private var INSTANCE: AppDatabase? = null

        fun getDatabase(context: Context): AppDatabase {
            return INSTANCE ?: synchronized(this) {
                val instance = Room.databaseBuilder(
                    context.applicationContext,
                    AppDatabase::class.java,
                    "detector-db"
                )
                .fallbackToDestructiveMigration(dropAllTables = true)
                .setJournalMode(JournalMode.WRITE_AHEAD_LOGGING) // Enable WAL for better concurrency
                .build()
                INSTANCE = instance
                instance
            }
        }
    }
}
