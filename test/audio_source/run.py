from pathlib import Path
import os
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as directory:
    # Consume triggers through the production callback block, including the
    # granular reset. This guards against clearing a trigger before resetting.
    callback = (root / 'lib/audio_callback.h').read_text()
    start = callback.index('  if (phase_change) {')
    end = callback.index('\n  if (audio_was_muted)', start)
    (Path(directory) / 'consume_phase.h').write_text(callback[start:end])
    start = callback.index('    FRESULT read_result=zd_f_read(')
    end = callback.index('    if (!phase_forward)', start)
    (Path(directory) / 'read_source.h').write_text(callback[start:end])
    start = callback.index('  if (!phase_change && !realtime_stretch_is_active()) {')
    end = callback.index('\n  if (phase_change) {', start)
    (Path(directory) / 'source_bounds.h').write_text(callback[start:end])
    driver = (root / 'lib/my_pico_audio_i2s/audio_i2s.c').read_text()
    start = driver.index('#ifdef INCLUDE_ECTOCORE\n#define AUDIO_GAP_PRESERVE_LEFT')
    end = driver.index('static void __isr', start)
    (Path(directory) / 'gap_config.h').write_text(driver[start:end])
    start = driver.index('  silence_buffer.sample_count =')
    end = driver.index('  __mem_fence_release();', start)
    (Path(directory) / 'silence_setup.h').write_text(driver[start:end])
    start = driver.index('static inline void audio_start_dma_transfer() {')
    end = driver.index('// irq handler for DMA', start)
    (Path(directory) / 'start_dma.h').write_text(driver[start:end])
    for name, frames, flags in (('gap',256,('-DINCLUDE_ZEPTOCORE=1',)),
                                ('gap',256,('-DINCLUDE_ECTOCORE=1',)),
                                ('short',256,()), ('short',441,()), ('resample',441,()),
                                ('silent_switch',441,()), ('stretch',256,()), ('stretch',441,())):
        exe = str(Path(directory) / f"{name}-{frames}")
        subprocess.run([os.environ.get('CC','cc'), '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=address,undefined', '-Ilib', f'-I{directory}', '-Itest/seek_diagnostics/stubs',
                        '-Ilib/my_pico_audio/include', '-Ilib/my_pico_audio_i2s/include',
                        *flags, f'-DSAMPLES_PER_BUFFER={frames}', f'test/audio_source/test_{name}.c',
                        '-lm', '-o', exe], cwd=root, check=True)
        subprocess.run([exe], check=True, timeout=45)
