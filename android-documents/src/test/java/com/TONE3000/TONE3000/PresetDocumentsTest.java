package com.TONE3000.TONE3000;

import android.content.Context;
import android.net.Uri;
import java.io.ByteArrayOutputStream;
import java.io.OutputStream;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.zip.ZipOutputStream;
import java.util.zip.ZipEntry;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.Shadows;
import org.robolectric.annotation.Config;
import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 29, manifest = Config.NONE)
public class PresetDocumentsTest {
    private final Uri uri = Uri.parse("content://com.example.files/documents/2026%2Fexport%20rigs.zip");
    private Context app;
    private Path file;

    @Before
    public void setup() throws Exception {
        app = RuntimeEnvironment.getApplication();
        file = Files.createTempFile("rig-backup", ".zip");
        try (ZipOutputStream zip = new ZipOutputStream(Files.newOutputStream(file))) {
            zip.putNextEntry(new ZipEntry("Lead.t3kpreset"));
            byte[] data = new byte[100_000];
            new java.util.Random(0).nextBytes(data);
            zip.write(data);
        }
    }

    @After
    public void cleanup() throws Exception { Files.deleteIfExists(file); }

    private boolean export(OutputStream stream) {
        Shadows.shadowOf(app.getContentResolver()).registerOutputStream(uri, stream);
        return PresetDocuments.exportBackup(app, file.toString(), uri.toString());
    }

    @Test
    public void exactBytes() throws Exception {
        ByteArrayOutputStream dst = new ByteArrayOutputStream();
        assertTrue(export(dst));
        assertArrayEquals(Files.readAllBytes(file), dst.toByteArray());
    }

    @Test
    public void writeFailureCanRetry() {
        assertFalse(export(new OutputStream() {
            @Override public void write(int b) throws IOException { throw new IOException("Full"); }
        }));
        assertTrue(export(new ByteArrayOutputStream()));
    }

    @Test
    public void closeFailureIsReported() {
        assertFalse(export(new ByteArrayOutputStream() {
            @Override public void close() throws IOException { throw new IOException("Provider lost"); }
        }));
    }

    @Test
    public void deniedGrantIsReported() {
        Shadows.shadowOf(app.getContentResolver()).registerOutputStreamSupplier(uri, () -> {
            throw new SecurityException();
        });
        assertFalse(PresetDocuments.exportBackup(app, file.toString(), uri.toString()));
    }

    @Test
    public void invalidSourceNeverWrites() throws Exception {
        Files.write(file, new byte[0]);
        ByteArrayOutputStream dst = new ByteArrayOutputStream();
        assertFalse(export(dst));
        Files.delete(file);
        assertFalse(export(dst));
        assertEquals(0, dst.size());
    }

    @Test
    public void nonContentUriRejected() {
        assertFalse(PresetDocuments.exportBackup(app, file.toString(), "file:///not-a-provider.zip"));
    }
}
