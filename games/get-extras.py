"""Fetch exact upstream test programs. Verify cached and fresh downloads."""
import hashlib
from pathlib import Path
import time
import tempfile
from urllib.parse import quote
from urllib.request import urlopen

games = [
    ("JoshLeonard/defuse64", "e22f554f535777d2b314ff56589df1be652f986c",
     "dist/defuse64.prg", "5ecf23c4c0d35d863ace32ef6d007949a2d1aaa00234a0069223cb962ed985b6"),
    ("juliannemosca/rays-pills", "75e7ccb064e8212562c5f23ec37b40e301c12922",
     "bin/rays-pills.prg", "87c278ed2d29e5214d5a86d136e6bc67622256e8be65143b159ba40b14e7629c"),
    ("jaydarkseed757/c64-hangman", "302dd63492ec0c7255f03d8f3a80a43c16b2c20e",
     "build/hangman-xl-packed.prg", "0c060d9d836640d43c4825ce2becbba5b5be3689a3867db03799bf724c05c821"),
    ("domsim1/Ping-Pong-C64", "645baac74763605e2702fc059c8fece83dd0b4e4",
     "src/pong.prg", "47079b763123532a38ee043b9ebac291a353cd0d4cf6fde573bd4d8982878628"),
    ("reineckm/c64MultiMan", "bdc2c346d4aa593400a7e985597736fd88698fcd",
     "src/mm.prg", "2fe1ee8f1111788d0d9ff7d94106020242492cb5e6553e75ed7fa00186f5ade3"),
    ("nicolabrogelli/C64Wolf", "9d40a4600eb69448ca77a2f171bc41cddcfd549d",
     "wolf.prg", "b52db91aa6335d40bb15d73a77dafe0073024fd5b4b9b20fcdf48029baeb87c1"),
    ("borje/ghosthour", "b58052de4868cb4071b303fae29572d8a230e0e1",
     "play/ghosthour.prg", "06c2a03c2f3293ccddd260636555ee95ab7872c677de171f3554abc9da15593d"),
    ("codeEbooks/Dreadcastle_C64", "fba4346643752a136d743685c732cd5d92b86d21",
     "releases/dreadcastle-1.2.prg", "467c6288a57ed08b31174cbf354ab2836ca6deb30083a32d119a25ff3dd3633b"),
    ("codeEbooks/Cryptmorrow_C64", "b7992b23ccfc6e41a571a37caaab75bf97852410",
     "releases/cryptmorrow-1.0.1.prg", "a51f4f5eca5c318c4f85ea32f2be05bcadbad36995b862db453cf4d62cb9e2c6"),
    ("ByronStout/Hammurabi64", "30c09fc1675c59aab46303c47229a3c5a1a5c222",
     "hammurabi.prg", "af84b39bbea99858e9a5550da02b50d310454c9bc55e81ef592e0fae3d06a13c"),
    ("ruerob/parking_ticket_c64", "6b9783735c8f07b02abfeba9a82f20f507a076bc",
     "parking.prg", "9cdb6a1b71e3b679a35c39d3cd92e84f4c3b0ccf6764a6f7bcb33130299a4629"),
    ("TedDallas/laserinvaders", "860c6e95767d279e2335a26dbf79fb4c9e2d3f39",
     "laserinvaders.d64", "e74a61e07d71ecaa801a2fcd02ba27b2bfe84325245fc53b7d8d8b6586899ce5"),
    ("DarwinNE/C64maze", "26366c16c8c0f88ae87fb5af9b10fd037f6caec8",
     "c64maze.prg", "67de75de0054819f962442365652eeb6fa100d989790d6940daa488414216504"),
    ("sidchoudhuri/c64circuits", "63e141cf04a74555841e2c8d2d61ddb0d3829532",
     "c64circuits.prg", "2deafb863a6438ddbcaed51cec45f7f2d04106cb8f00f6a9c07834ebdac49b65"),
    ("vandabbin/hearts-n-bones", "d25e81802e4f129e335f53b8c04e29300c41ae7d",
     "hearts n bones.d64", "eacffef386cf81924c667d63672195c128f9571efe996f65298dba790b7537f3"),
    ("rosdec/lander64", "7be513ccf04d21a3cd9bd06f866835e8217542a8",
     "tenliner/tenlander.prg", "ef2a0a7ef0f3b572168673094d79c20fbbd2969481ac7570225acdbef778803b"),
    ("stefanpn/balloonflight", "7f24ee46403146ae64d6480191ebab70212fecfa",
     "main.prg", "c0b52749f70a9b3604bab8a553b154b29395d103008afce6df3e31e45cfdb294"),
    ("SPixs/TinyBubbles", "ea1047954ce933df7437d96162f35f8fabc3c47a",
     "docs/TinyBubbles.d64", "eb603fa8b5816b49c46513b459f11503eec511177869306b8acb73d44c072cc2"),
    ("carloBarazzetta/CARD_Games_C64", "7f116c2ace5b73d2c87d2746522c76ec93cfc427",
     "BlackJack.D64", "ccd0e26c9c1bf2296d534d56ce80e70270199b3306fcc78e120e6936145e4930"),
    ("carloBarazzetta/CARD_Games_C64", "7f116c2ace5b73d2c87d2746522c76ec93cfc427",
     "Briscola-en.D64", "d78c5e94a55c6c338e84c465abb20b101d3fa1af12a820c62ced8428f2ead710"),
    ("ricardoquesada/c64-the-uni-games", "7f2824a3b7d093b2c31781c55369bb7754eee84a",
     "bin/unigames.d64", "a15a9e41fb9033260c9462af7014b03012f5699e08af2bb7ab35679cdf668133"),
    ("simopa/RONINO", "78c92bd6bdff15727eddd3e06795f436d8e350e7",
     "ronino.prg", "69f8652bcb61d8f64feaae98a114f23927f18dc82f5699847a41005b8f91cfb5"),
    ("troydtaylor/gladsheim", "4c1d4be2e8b7f305f94afe5492078186f249605a",
     "dist/gladsheim-nomusic.d64", "85332e61bd79413a9097a0bef7354ed8b5db3811ba1a21422f1a09c1d460ad3e"),
    ("mokrates/c64-tron", "4e592da7f7482e98c27f38fd9722c27af5e89e35",
     "motron.d64", "d5796cc5f953b616e7577f596a5b397cac406fca11a7cad21fc243330dcafb7f"),
    ("FabrizioRadica/C64PanikBoom_RogueLike", "5df5868d340504fedaae602f0398632cdb883b6d",
     "panik_boom.prg", "b9e557fca6621be86998ec328893ddcffedbc3ab3b4884e43c89144673889e6b"),
    ("jmarucha/snek64", "257bf781aadb335cdb3c07a3901a423a1aacc300",
     "dist/snek64.prg", "6858dd9b009ab40c1901cdb0270257715909638291ae530bc5b9f2850328edd0"),
    ("de-mux/c64-crowboy-demo", "8448eca82834bc25a43a024cbf93a9966f3893a8",
     "crowboy.prg", "22c4a19929c2fb8b9e9d9403090d73adc425240bd35ea9abe3f58cb82866763f"),
    ("gborp/back-to-nature-c64-remake", "23c1039a5f74224277d97c5114afc20e7886dfb3",
     "c64/BACK_TO_.PRG", "83c2ff1f171bfda5c2c90ed3e3aca4b023384a909dda5b3ddf31d4fa1875331d"),
    ("arekbr/Raid-on-fort-Knox-deluxe--C64-PAL-Release", "d99372b0fbd4972ada09f53c31bf30e14c917413",
     "release/raid-on-fort-knox-deluxe.d64", "fe893b25c6ad8c701a973bf6f3b39015d1710706212ad8cc117c2077340a94f4"),
    ("wertstahl/C-Rex-Offline-C64", "182ca8fdd1deea35b0181c57091605028ed893d2",
     "prg/C-REX-OFFLINE-Final.prg", "894e968254ab795cb39d5217680053ddf4ebba964868fb1b3b07472fc1d00e41"),
]

cache = Path(__file__).resolve().parent / 'extras'
cache.mkdir(exist_ok=True)
for repo, revision, path, digest in games:
    # Keep generic upstream filenames and names containing spaces usable.
    aliases = {'BACK_TO_.PRG': 'nature.prg', 'C-REX-OFFLINE-Final.prg': 'rex.prg',
               'raid-on-fort-knox-deluxe.d64': 'raid.d64',
               'BlackJack.D64': 'blackjack.d64', 'Briscola-en.D64': 'briscola.d64',
               'gladsheim-nomusic.d64': 'gladsheim.d64', 'main.prg': 'balloonflight.prg', 'hearts n bones.d64': 'hearts.d64'}
    dest = cache / aliases.get(Path(path).name, Path(path).name)
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        source = dest if dest.exists() else Path(tmp) / dest.name
        if source != dest:
            url = f'https://raw.githubusercontent.com/{repo}/{revision}/{quote(path)}'
            for attempt in range(3):
                try:
                    with urlopen(url, timeout=60) as response:
                        source.write_bytes(response.read())
                    break
                except OSError:
                    if attempt == 2:
                        raise
                    time.sleep(2 ** attempt)
        if hashlib.sha256(source.read_bytes()).hexdigest() != digest:
            raise SystemExit(f'Unexpected contents for {dest}')
        if source != dest:
            source.replace(dest)
