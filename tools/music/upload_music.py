# PlatformIO extra script: adds `pio run -t uploadmusic`, which writes music/music.bin (built by
# tools/music/build.sh) to the "audio" partition of partitions.csv.
import csv
import os

Import("env")  # noqa: F821  (provided by PlatformIO's SCons)


def audio_offset():
    table = os.path.join(env["PROJECT_DIR"], env.GetProjectOption("board_build.partitions"))
    with open(table) as handle:
        for row in csv.reader(line for line in handle if not line.lstrip().startswith("#")):
            if row and row[0].strip() == "audio":
                return row[3].strip()
    raise SystemExit("no 'audio' partition in " + table)


def upload_music(target, source, env):
    image = os.path.join(env["PROJECT_DIR"], "music", "music.bin")
    if not os.path.isfile(image):
        print("music/music.bin is missing: run tools/music/build.sh first")
        return 1
    if not env.subst("$UPLOAD_PORT"):
        env.AutodetectUploadPort(env)
    command = " ".join([
        '"$UPLOADER"', "--chip", "esp32s3", "--port", '"$UPLOAD_PORT"', "--baud", "$UPLOAD_SPEED",
        "--before", "default-reset", "--after", "hard-reset",
        "write-flash", "-z", audio_offset(), '"%s"' % image,
    ])
    return env.Execute(env.subst(command))


env.AddCustomTarget(
    "uploadmusic", None, upload_music,
    title="Upload music", description="Write music/music.bin to the audio partition")
