"""Exercise the CPU, BASIC POKEs and SDL audio driver without using speakers."""
from pathlib import Path
import array, os, subprocess, tempfile, time

root = Path(__file__).resolve().parent
for app in ['ntv64', 'monitor/monitor']:
    with tempfile.TemporaryDirectory() as directory:
        raw = Path(directory) / 'output.raw'
        env = dict(os.environ, SDL_AUDIODRIVER='disk', SDL_VIDEODRIVER='dummy',
                   SDL_DISKAUDIOFILE=str(raw), SDL_AUDIO_DISK_OUTPUT_FILE=str(raw))
        env.pop('NTV64_MUTE', None)
        with subprocess.Popen([root/app, root/'sound.bas'], cwd=directory, env=env,
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE) as process:
            try:
                if app!='ntv64':
                    # Let the program finish and return to the monitor's READY prompt.
                    # Startup delays shorten the recording. The last click is at 3.2 s.
                    time.sleep(6)
                    assert process.poll() is None, 'monitor terminated early'
                    process.terminate()
                text = process.communicate(timeout=8)[0]
                if app=='ntv64':
                    assert process.returncode==0 and b'NOISE' in text and b'ERROR' not in text, text
            finally:
                if process.poll() is None:
                    process.kill()
        samples = array.array('h', raw.read_bytes())
        # SDL2-compat can convert our mono stream to two identical channels.
        if samples[::2]==samples[1::2]:
            samples = samples[::2]
        # Locate bursts separated by at least 40 ms of quiet. Setting and
        # clearing the volume register clicks before and after four notes.
        active = [i for i,x in enumerate(samples) if abs(x)>300]
        breaks = [i for i in range(1,len(active)) if active[i]-active[i-1]>1920]
        bursts = [(active[a],active[b-1]) for a,b in zip([0]+breaks, breaks+[len(active)])]
        assert len(bursts)==6, (app, len(bursts), 'bursts')
        for start,end in (bursts[0],bursts[-1]):
            assert end-start<4800, (app,'long volume click')
        assert samples[bursts[0][0]]>0>samples[bursts[-1][0]], (app,'click direction')
        rates = []
        for start,end in bursts[1:-1]:
            assert end-start>12000, (app,'short burst')
            section = samples[start+2400:start+12000]
            rates.append(5*sum(x<0<=y for x,y in zip(section,section[1:])))
        assert all(abs(rate-440)<=10 for rate in rates[:3]), rates
        assert rates[3]>800 and max(map(abs,samples[-960:]))<100, rates
        print(app, 'passed: triangle, saw, pulse (Hz)',rates[:3], 'noise and release')
