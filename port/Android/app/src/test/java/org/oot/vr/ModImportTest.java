package org.oot.vr;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.nio.charset.Charset;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

import org.apache.commons.compress.archivers.sevenz.SevenZArchiveEntry;
import org.apache.commons.compress.archivers.sevenz.SevenZOutputFile;
import org.apache.commons.compress.archivers.zip.ZipArchiveEntry;
import org.apache.commons.compress.archivers.zip.ZipArchiveOutputStream;
import org.apache.commons.compress.utils.SeekableInMemoryByteChannel;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class ModImportTest {

    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private static ByteArrayInputStream zip(String... namesAndContents) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream out = new ZipOutputStream(bytes)) {
            for (int i = 0; i < namesAndContents.length; i += 2) {
                out.putNextEntry(new ZipEntry(namesAndContents[i]));
                out.write(namesAndContents[i + 1].getBytes("UTF-8"));
                out.closeEntry();
            }
        }
        return new ByteArrayInputStream(bytes.toByteArray());
    }

    private static SeekableInMemoryByteChannel sevenZ(String... namesAndContents) throws IOException {
        SeekableInMemoryByteChannel bytes = new SeekableInMemoryByteChannel();
        try (SevenZOutputFile out = new SevenZOutputFile(bytes)) {
            for (int i = 0; i < namesAndContents.length; i += 2) {
                SevenZArchiveEntry entry = new SevenZArchiveEntry();
                entry.setName(namesAndContents[i]);
                out.putArchiveEntry(entry);
                out.write(namesAndContents[i + 1].getBytes("UTF-8"));
                out.closeArchiveEntry();
            }
        }
        return new SeekableInMemoryByteChannel(Arrays.copyOf(bytes.array(), (int) bytes.size()));
    }

    @Test
    public void aModFileGoesIntoTheModsFolder() throws IOException {
        File mods = tmp.newFolder("mods");
        byte[] data = {1, 2, 3};
        ModImport.Result r = ModImport.importFile("Translation.O2R", new ByteArrayInputStream(data), mods);
        assertEquals(1, r.added);
        assertEquals(0, r.skipped);
        assertArrayEquals(data, Files.readAllBytes(new File(mods, "Translation.O2R").toPath()));
    }

    @Test
    public void anOtrFileIsAMod() throws IOException {
        File mods = tmp.newFolder("mods");
        assertEquals(1, ModImport.importFile("pack.otr", new ByteArrayInputStream(new byte[1]), mods).added);
    }

    @Test
    public void aZipGivesItsModsInAFolderWithItsName() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.importFile("font_2_.zip",
            zip("font_2_/font_es.o2r", "font", "readme.txt", "text", "other/pack.otr", "pack"), mods);
        assertEquals(2, r.added);
        assertEquals("font",
            new String(Files.readAllBytes(new File(mods, "font_2_/font_2_/font_es.o2r").toPath()), "UTF-8"));
        assertTrue(new File(mods, "font_2_/other/pack.otr").isFile());
        assertFalse(new File(mods, "font_2_/readme.txt").exists());
    }

    @Test
    public void aZipEntryCannotWriteOutsideTheModsFolder() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.importFile("bad.zip", zip("../../escape.o2r", "x"), mods);
        assertFalse(new File(tmp.getRoot(), "escape.o2r").exists());
        assertTrue(new File(mods, "bad/escape.o2r").isFile());
    }

    @Test
    public void aZipNamedWithDotsStaysInTheModsFolder() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.importFile("...zip", zip("oot.o2r", "x"), mods);
        assertFalse(new File(tmp.getRoot(), "oot.o2r").exists());
        assertTrue(new File(mods, "mods-zip/oot.o2r").isFile());
    }

    @Test
    public void zipSubfoldersKeepFilesWithTheSameName() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.importFile("hd.zip", zip("1080p/x.o2r", "a", "720p/x.o2r", "b"), mods);
        assertEquals(2, r.added);
        assertEquals("a", new String(Files.readAllBytes(new File(mods, "hd/1080p/x.o2r").toPath()), "UTF-8"));
        assertEquals("b", new String(Files.readAllBytes(new File(mods, "hd/720p/x.o2r").toPath()), "UTF-8"));
    }

    @Test
    public void aZipWithANameThatIsNotUtf8IsAdded() throws IOException {
        // Some zip tools on Windows write the names in the code page of the PC, without the UTF-8 flag.
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream out = new ZipOutputStream(bytes, Charset.forName("IBM437"))) {
            out.putNextEntry(new ZipEntry("L\u00e9ame.txt"));
            out.closeEntry();
            out.putNextEntry(new ZipEntry("Espa\u00f1ol/font_es.o2r"));
            out.write("font".getBytes("UTF-8"));
            out.closeEntry();
            out.putNextEntry(new ZipEntry("text_es.o2r"));
            out.write("text".getBytes("UTF-8"));
            out.closeEntry();
        }
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.importFile("es.zip", new ByteArrayInputStream(bytes.toByteArray()), mods);
        assertEquals(2, r.added);
        assertEquals("font", new String(Files.readAllBytes(
            new File(mods, "es/Espa_ol/font_es.o2r").toPath()), "UTF-8"));
        assertEquals("text", new String(Files.readAllBytes(new File(mods, "es/text_es.o2r").toPath()), "UTF-8"));
    }

    @Test
    public void aZipWithAUnicodePathFieldUsesThatName() throws IOException {
        // Some zip tools write the name in the code page, and the name in UTF-8 in an extra field.
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipArchiveOutputStream out = new ZipArchiveOutputStream(bytes)) {
            out.setEncoding("IBM437");
            out.setUseLanguageEncodingFlag(false);
            out.setCreateUnicodeExtraFields(ZipArchiveOutputStream.UnicodeExtraFieldPolicy.ALWAYS);
            out.putArchiveEntry(new ZipArchiveEntry("Espa\u00f1ol/font_es.o2r"));
            out.write("font".getBytes("UTF-8"));
            out.closeArchiveEntry();
        }
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.importFile("es.zip", new ByteArrayInputStream(bytes.toByteArray()), mods);
        assertEquals(1, r.added);
        assertTrue(new File(mods, "es/Espa\u00f1ol/font_es.o2r").isFile());
    }

    @Test
    public void aZipWithoutModsIsSkipped() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.importFile("photos.zip", zip("a.png", "x"), mods);
        assertEquals(0, r.added);
        assertEquals(1, r.skipped);
    }

    @Test
    public void otherFilesAreSkipped() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.importFile("rom.z64", new ByteArrayInputStream(new byte[1]), mods);
        assertEquals(0, r.added);
        assertEquals(1, r.skipped);
        assertEquals(0, mods.list().length);
    }

    @Test
    public void onlyTheFileNameOfTheSelectedFileIsUsed() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.importFile("../x/../mod.o2r", new ByteArrayInputStream(new byte[1]), mods);
        assertTrue(new File(mods, "mod.o2r").isFile());
    }

    @Test
    public void a7zGivesItsModsInAFolderWithItsName() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.import7z("reloaded-hd.7z",
            sevenZ("Reloaded_HD.o2r", "hd", "readme.txt", "text", "extra/pack.otr", "pack"), mods);
        assertEquals(2, r.added);
        assertEquals(0, r.skipped);
        assertEquals("hd",
            new String(Files.readAllBytes(new File(mods, "reloaded-hd/Reloaded_HD.o2r").toPath()), "UTF-8"));
        assertEquals("pack",
            new String(Files.readAllBytes(new File(mods, "reloaded-hd/extra/pack.otr").toPath()), "UTF-8"));
        assertFalse(new File(mods, "reloaded-hd/readme.txt").exists());
    }

    @Test
    public void a7zEntryCannotWriteOutsideTheModsFolder() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.import7z("bad.7z", sevenZ("../../escape.o2r", "x"), mods);
        assertFalse(new File(tmp.getRoot(), "escape.o2r").exists());
        assertTrue(new File(mods, "bad/escape.o2r").isFile());
    }

    @Test
    public void a7zWithoutModsIsSkipped() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.import7z("photos.7z", sevenZ("a.png", "x"), mods);
        assertEquals(0, r.added);
        assertEquals(1, r.skipped);
    }

    @Test
    public void aSkippedPartOfAZipDoesNotGoIntoTheModsFolder() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.importFile("3ds.zip",
            zip("3DS/01 Main Textures/main.o2r", "main", "3DS/02 Models/models.o2r", "models"), mods,
            Arrays.asList("01 main textures"));
        assertEquals(1, r.added);
        assertFalse(new File(mods, "3ds/3DS/01 Main Textures/main.o2r").exists());
        assertTrue(new File(mods, "3ds/3DS/02 Models/models.o2r").isFile());
    }

    @Test
    public void aSkippedPartOfA7zDoesNotGoIntoTheModsFolder() throws IOException {
        File mods = tmp.newFolder("mods");
        ModImport.Result r = ModImport.import7z("3ds.7z",
            sevenZ("01 Main Textures/main.o2r", "main", "02 Models/models.o2r", "models", "02 Models/extra.o2r", "x"),
            mods, Arrays.asList("01 Main Textures", "02 Models/extra.o2r"));
        assertEquals(1, r.added);
        assertFalse(new File(mods, "3ds/01 Main Textures/main.o2r").exists());
        assertFalse(new File(mods, "3ds/02 Models/extra.o2r").exists());
        assertTrue(new File(mods, "3ds/02 Models/models.o2r").isFile());
    }

    @Test
    public void aSkipMatchesOnlyAWholePart() {
        assertTrue(ModImport.skipped("a/01 Main Textures/b.o2r", Arrays.asList("01 Main Textures")));
        assertFalse(ModImport.skipped("a/01 Main Textures HD/b.o2r", Arrays.asList("01 Main Textures")));
        assertFalse(ModImport.skipped("a/b.o2r", Arrays.asList("")));
    }
}
