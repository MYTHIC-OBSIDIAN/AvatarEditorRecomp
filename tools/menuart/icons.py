"""The tile icons, each drawn in a 100x100 box. {F} main, {M} mid tone, {K} the panel showing through, {O} accent."""

def _face(extra="", head="{M}"):
    return (f'<path d="M26 34Q26 10 50 10T74 34V52Q74 74 50 84Q26 74 26 52Z" fill="{head}"/>' + extra)

EYE = ('<path d="M8 52Q28 26 52 26T94 52Q74 76 52 76T8 52Z" fill="{F}"/><circle cx="51" cy="51" r="19" fill="{K}"/>'
       '<circle cx="51" cy="51" r="12" fill="{M}"/><circle cx="51" cy="51" r="6" fill="{K}"/><circle cx="57" cy="45" r="4" fill="{F}"/>')
BROW = '<path d="M12 {y}Q42 {a} 90 {b}L86 {c}Q46 {d} 18 {e}Z" fill="{F}"/>'

def brow(y):
    return (f'<path d="M10 {y}Q38 {y-24} 90 {y-12}L86 {y}Q44 {y-8} 18 {y+8}Z" fill="{{F}}"/>')

def scale(svg, s, x=0, y=0):
    return f'<g transform="translate({x} {y}) scale({s})">{svg}</g>'

SHIRT = '<path d="M34 12L10 24L4 50L20 55L24 44V90H76V44L80 55L96 50L90 24L66 12Q50 26 34 12Z" fill="{F}"/><path d="M34 12Q50 26 66 12L62 10Q50 20 38 10Z" fill="{M}"/><path d="M24 62H76V67H24Z" fill="{K}" opacity=".55"/>'
SHIRT_F = '<path d="M32 12L12 24L8 60L20 62L26 42Q32 58 27 90H73Q68 58 74 42L80 62L92 60L88 24L68 12Q50 40 32 12Z" fill="{F}"/><path d="M29 66H71L72 72H28Z" fill="{K}" opacity=".55"/>'
TROUSERS = '<path d="M26 8H74L82 94H58L50 40L42 94H18Z" fill="{F}"/><path d="M26 8H74L75 17H25Z" fill="{M}"/>'
TROUSERS_F = '<path d="M24 8H76L82 44Q66 50 52 46L50 30L48 46Q34 50 18 44Z" fill="{F}"/><path d="M23 50Q35 54 46 51L44 94H28Z M77 50Q65 54 54 51L56 94H72Z" fill="{M}"/><path d="M24 8H76L77 16H23Z" fill="{K}" opacity=".5"/>'
PERSON = '<circle cx="{x}" cy="24" r="14" fill="{c}"/>'

def person(x, y, s, c, dress=False):
    body = ('<path d="M-13 -2H13L22 34H-22Z M-10 34H-2V56H-10Z M2 34H10V56H2Z" fill="%s"/>' if dress else
            '<path d="M-15 -2Q-15 -4 -11 -4H11Q15 -4 15 0V26H9V56H1V30H-1V56H-9V26H-15Z" fill="%s"/>') % c
    return f'<g transform="translate({x} {y}) scale({s})"><circle cx="0" cy="-16" r="10" fill="{c}"/>{body}</g>'

BUST = '<circle cx="50" cy="30" r="21" fill="{c}"/><path d="M12 92Q12 58 50 58T88 92Z" fill="{c}"/>'

def bust(c, x=0, y=0, s=1.0, hair=False):
    g = BUST.replace('{c}', c)
    if hair:
        g = '<path d="M24 58Q18 6 50 6T76 58Q68 50 50 50T24 58Z" fill="%s"/>' % c + g
    return scale(g, s, x, y)

ARROW_R = '<path d="M4 42H56V24L90 50L56 76V58H4Z" fill="{F}"/>'
TROPHY = ('<path d="M28 10H72V34Q72 58 50 62Q28 58 28 34Z" fill="{F}"/><path d="M28 16H8Q8 44 32 48L30 40Q17 36 16 24H28Z M72 16H92Q92 44 68 48L70 40Q83 36 84 24H72Z" fill="{M}"/>'
          '<path d="M45 60H55V74H45Z" fill="{M}"/><path d="M30 74H70V82H76V92H24V82H30Z" fill="{F}"/><path d="M36 16H42V46Q36 42 36 34Z" fill="{K}" opacity=".45"/>')
CAMERA = ('<path d="M8 28H30L37 16H63L70 28H92Q96 28 96 32V80Q96 84 92 84H8Q4 84 4 80V32Q4 28 8 28Z" fill="{F}"/><circle cx="50" cy="55" r="22" fill="{K}"/>'
          '<circle cx="50" cy="55" r="15" fill="{M}"/><circle cx="50" cy="55" r="8" fill="{K}"/><path d="M76 36H88V43H76Z" fill="{O}"/>')
DOOR = '<path d="M50 8H92V92H50V82H82V18H60V34H50Z" fill="{M}"/><path d="M4 42H42V26L70 50L42 74V58H4Z" fill="{F}"/>'
HAIR = _face('', '{M}') + '<path d="M20 50Q8 4 44 6Q60 0 74 12Q90 22 80 52L74 44Q74 30 62 26Q46 38 30 32Q24 36 26 46Z" fill="{F}"/>'
NOSE = '<path d="M54 6Q50 40 24 66Q18 84 40 84Q46 94 60 88Q76 90 76 76Q78 64 66 58Q62 34 66 6Z" fill="{F}"/><path d="M40 84Q46 78 54 82Q58 86 60 88Q46 94 40 84Z" fill="{K}" opacity=".6"/>'
EAR = '<path d="M30 40Q30 8 58 8T84 40Q84 58 68 66Q64 92 46 92Q34 90 36 74Q28 60 30 40Z" fill="{F}"/><path d="M42 42Q42 20 58 20T72 40Q72 52 58 56Q58 70 50 74L46 66Q50 58 48 52Q58 50 60 40Q58 32 52 36Q50 44 46 50Z" fill="{K}"/>'
MOUTH = '<path d="M6 48Q26 26 42 32Q50 38 58 32Q74 26 94 48Q76 78 50 78T6 48Z" fill="{F}"/><path d="M14 48Q34 44 50 48T86 48Q70 62 50 62T14 48Z" fill="{K}"/><path d="M26 50Q50 46 74 50Q62 55 50 55T26 50Z" fill="{M}"/>'
MOUTH_M = '<path d="M8 40Q50 62 92 40Q84 70 50 70T8 40Z" fill="{F}"/><path d="M20 49Q50 60 80 49Q72 62 50 62T20 49Z" fill="{K}" opacity=".7"/><path d="M36 80H64V85H36Z" fill="{M}"/>'
CHIN = '<path d="M18 6Q18 62 34 80Q42 90 50 90T66 80Q82 62 82 6H70Q70 30 50 30T30 6Z" fill="{M}"/><path d="M30 46Q50 40 70 46Q62 62 50 62T30 46Z" fill="{F}"/>'
FACE = _face('<circle cx="39" cy="42" r="5" fill="{K}"/><circle cx="61" cy="42" r="5" fill="{K}"/><path d="M38 62Q50 70 62 62L60 58Q50 64 40 58Z" fill="{K}"/>', '{F}')
FRECKLES = _face('<circle cx="39" cy="38" r="5" fill="{K}"/><circle cx="61" cy="38" r="5" fill="{K}"/>' + ''.join(f'<circle cx="{x}" cy="{y}" r="2.4" fill="{{O}}"/>' for x, y in ((34, 52), (40, 56), (33, 59), (60, 56), (66, 52), (67, 59))) + '<path d="M42 68H58V72H42Z" fill="{K}"/>', '{F}')
SKIN = _face('<path d="M34 24H66V27H34Z M38 31H62V34H38Z" fill="{K}" opacity=".6"/><circle cx="39" cy="45" r="5" fill="{K}"/><circle cx="61" cy="45" r="5" fill="{K}"/><path d="M34 56L38 66M66 56L62 66" stroke="{K}" stroke-width="3"/><path d="M42 69H58V73H42Z" fill="{K}"/>', '{F}')
BEARD = _face('<circle cx="39" cy="38" r="4.5" fill="{K}"/><circle cx="61" cy="38" r="4.5" fill="{K}"/>', '{M}') + '<path d="M24 44Q34 58 42 54Q50 48 58 54Q66 58 76 44V58Q74 84 50 92Q26 84 24 58Z" fill="{F}"/><path d="M40 63Q50 60 60 63Q56 70 50 70T40 63Z" fill="{K}"/>'
SHAPE = '<path d="M30 34Q30 12 50 12T70 34V52Q70 72 50 82Q30 72 30 52Z" fill="none" stroke="{F}" stroke-width="6"/><path d="M4 48L16 36V60Z M96 48L84 36V60Z" fill="{O}"/><path d="M50 26V68M38 46H62" stroke="{M}" stroke-width="3" stroke-dasharray="5 4"/>'
def body(dress): return person(42, 34, 1.0, '{F}', dress) + '<path d="M84 8L95 24H88V76H95L84 92L73 76H80V24H73Z" fill="{O}"/>'
HAT = '<path d="M14 58Q12 16 50 14T84 56Q48 44 14 58Z" fill="{F}"/><path d="M14 62Q50 46 84 60Q100 70 96 80Q60 62 14 72Z" fill="{M}"/><circle cx="50" cy="13" r="4" fill="{M}"/><path d="M50 16Q38 30 38 48M50 16Q62 30 63 49" stroke="{K}" stroke-width="2.5" fill="none" opacity=".6"/>'
HAT_F = '<path d="M20 52Q20 18 50 18T80 52Z" fill="{F}"/><path d="M4 62Q4 52 22 52H78Q96 52 96 62Q96 72 50 72T4 62Z" fill="{M}"/><path d="M20 44H80V52H20Z" fill="{O}"/>'
SHOE = '<path d="M8 22H44L52 40Q60 52 80 54Q96 58 96 72H8Z" fill="{F}"/><path d="M6 75H98V80Q98 86 90 86H12Q6 86 6 80Z" fill="{M}"/><path d="M44 34L56 28M48 42L60 35M55 49L66 42" stroke="{K}" stroke-width="4"/><path d="M8 22H20V72H8Z" fill="{M}" opacity=".6"/>'
GLASSES = '<path d="M4 34H44V52Q42 70 26 70T6 52Z M56 34H96L94 52Q92 70 74 70T56 52Z" fill="{F}"/><path d="M44 38Q50 34 56 38V44Q50 40 44 44Z" fill="{F}"/><path d="M12 40H36L18 58Q12 52 12 40Z M64 40H88L70 58Q64 52 64 40Z" fill="{M}"/><path d="M2 26H12V34H2Z M88 26H98V34H88Z" fill="{M}"/>'
WATCH = '<path d="M34 4H66L70 24H30Z M30 76H70L66 96H34Z" fill="{M}"/><circle cx="50" cy="50" r="32" fill="{F}"/><circle cx="50" cy="50" r="23" fill="{K}"/><path d="M50 34V51L62 58" stroke="{F}" stroke-width="5" fill="none"/><path d="M82 44H89V56H82Z" fill="{O}"/>'
ACCESS = scale(GLASSES, .78, 0, -8) + scale(WATCH, .55, 46, 44)
RING = '<circle cx="50" cy="62" r="27" fill="none" stroke="{F}" stroke-width="10"/><path d="M34 10H66L76 24L50 46L24 24Z" fill="{M}"/><path d="M34 10L50 46L66 10Z" fill="{F}"/><path d="M24 24H76" stroke="{K}" stroke-width="2.5"/>'
EARRING = '<path d="M42 4H58V22H42Z" fill="{M}"/><circle cx="50" cy="8" r="6" fill="{F}"/><circle cx="50" cy="58" r="30" fill="none" stroke="{F}" stroke-width="9"/><circle cx="50" cy="88" r="8" fill="{O}"/>'
GLOVE = '<path d="M24 92V56L8 40Q6 32 14 32L28 44V14Q34 8 38 14V38H42V8Q48 2 54 8V38H58V12Q64 6 69 12V42H72V24Q78 18 83 24V60Q82 74 74 92Z" fill="{F}"/><path d="M24 80H78L74 94H24Z" fill="{M}"/><path d="M36 52H72V57H36Z" fill="{K}" opacity=".5"/>'
GLOVE_F = GLOVE.replace('<path d="M36 52H72V57H36Z" fill="{K}" opacity=".5"/>', '<path d="M30 48H80V53H30Z M29 60H80V65H29Z" fill="{K}" opacity=".5"/>')
GUITAR = '<g transform="rotate(42 50 50)"><path d="M46 -6H54V50H46Z" fill="{M}"/><path d="M42 -14H58V2H42Z" fill="{F}"/><path d="M32 50Q32 42 40 44Q50 50 60 44Q68 42 68 50Q66 58 72 68Q80 96 50 98Q20 96 28 68Q34 58 32 50Z" fill="{F}"/><circle cx="50" cy="66" r="8" fill="{K}"/><path d="M40 82H60V87H40Z" fill="{K}"/><path d="M47 50H53V84H47Z" fill="{M}"/></g>'
COSTUME = '<path d="M34 10L16 20L12 90H88L84 20L66 10L50 34Z" fill="{F}"/><path d="M34 10L50 34L66 10L58 8H42Z" fill="{M}"/><path d="M50 34L40 20L32 34L46 74H54L68 34L60 20Z" fill="{K}" opacity=".55"/><path d="M50 32L43 27V38Z M50 32L57 27V38Z" fill="{O}"/>'
COSTUME_F = '<path d="M36 6H42Q50 22 58 6H64V34L92 92H8L36 34Z" fill="{F}"/><path d="M36 32H64V39H36Z" fill="{O}"/><path d="M50 42V90M40 44L28 90M60 44L72 90" stroke="{K}" stroke-width="3" opacity=".55"/>'
HANGER = '<path d="M50 30V24Q60 20 56 12Q50 6 44 13" fill="none" stroke="{F}" stroke-width="5"/>'
def outfit(shirt): return scale(shirt, .62, 0, 2) + '<path d="M70 18H88V8L100 24L88 40V30H70Z M100 62H82V52L70 68L82 84V74H100Z" fill="{O}"/>' + scale(TROUSERS, .36, 13, 60)
BIN = '<path d="M20 30H80L74 94H26Z" fill="{F}"/><path d="M14 18H38V10H62V18H86V26H14Z" fill="{M}"/><path d="M38 40V84M50 40V84M62 40V84" stroke="{K}" stroke-width="5"/>'
LOCK = '<path d="M20 44H80V92H20Z" fill="{F}"/><path d="M30 44V30Q30 8 50 8T70 30V44H60V30Q60 18 50 18T40 30V44Z" fill="{M}"/><path d="M45 60H55V78H45Z" fill="{K}"/>'
AWARD_LOCKED = scale(TROPHY, .86, 0, 0) + scale(LOCK, .46, 54, 50)
CHECK = '<path d="M8 54L24 38L42 56L78 14L94 28L44 86Z" fill="{F}"/>'
CROSS = '<path d="M22 8L50 36L78 8L92 22L64 50L92 78L78 92L50 64L22 92L8 78L36 50L8 22Z" fill="{F}"/>'
CHEV_R = '<path d="M26 8H50L84 50L50 92H26L60 50Z" fill="{F}"/>'
CHEV_L = '<path d="M74 8H50L16 50L50 92H74L40 50Z" fill="{F}"/>'
CREATOR = scale('<g fill="none" stroke="{M}" stroke-width="5"><circle cx="50" cy="30" r="20"/><path d="M14 92Q14 60 50 60T86 92Z"/></g>', .72, 38, 4) + bust('{F}', -6, 18, .8)
CREATOR_F = scale('<g fill="none" stroke="{M}" stroke-width="5"><circle cx="50" cy="30" r="20"/><path d="M14 92Q14 60 50 60T86 92Z"/></g>', .72, 38, 4) + bust('{F}', -6, 18, .8, True)
CLOSET = scale(HANGER, .9, 5, -4) + scale(SHIRT, .66, 17, 16) + '<path d="M8 90H92V95H8Z" fill="{O}"/>'
CLOSET_F = CLOSET.replace(SHIRT, SHIRT_F)
STARTOVER = person(35, 42, .82, '{F}') + person(66, 42, .82, '{M}', True) + '<path d="M12 60A44 44 0 0 1 80 16" fill="none" stroke="{O}" stroke-width="5"/><path d="M76 4L96 20L74 30Z" fill="{O}"/>'
PUPPET = '<path d="M14 8H86V16H14Z" fill="{M}"/><path d="M30 16V46M70 16V46M50 16V30" stroke="{M}" stroke-width="3"/>' + person(50, 50, .8, '{F}')
BAG = '<path d="M16 32H84L90 94H10Z" fill="{F}"/><path d="M34 40V24Q34 8 50 8T66 24V40H59V24Q59 15 50 15T41 24V40Z" fill="{M}"/>'
def swatches(icon, colours, s=.74):
    chips = ''.join(f'<rect x="{4 + i * 24}" y="78" width="20" height="18" rx="2" fill="{c}" stroke="{{F}}" stroke-width="2"/>' for i, c in enumerate(colours))
    return scale(icon, s, 13, -2) + chips
PROFILE = '<path d="M10 90V74Q-4 40 16 18Q36 2 58 14Q68 22 66 36L76 52Q74 58 67 57Q68 66 65 72Q58 78 46 74V90Z"'
PALETTE_SKIN = scale(PROFILE + ' fill="#e8c7a2"/>', .8, 34, 10) + scale(PROFILE + ' fill="#b98455"/>', .8, 17, 14) + scale(PROFILE + ' fill="#6e4328"/>', .8, 0, 18)
CLOSED_EYE = brow(34) + '<path d="M12 48Q52 40 90 50Q76 74 50 74T12 48Z" fill="#8f6fae"/><path d="M10 48Q50 88 92 50" fill="none" stroke="{F}" stroke-width="6"/><path d="M28 70L22 80M50 77V88M72 71L78 81" stroke="{F}" stroke-width="5"/>'
BLUSH = _face('<circle cx="38" cy="38" r="5" fill="{K}"/><circle cx="62" cy="38" r="5" fill="{K}"/><circle cx="35" cy="56" r="8" fill="#d8604f"/><circle cx="65" cy="56" r="8" fill="#d8604f"/><path d="M42 68H58V72H42Z" fill="{K}"/>', '{F}')

# tile picture stem -> icon
TILES = {
    'goto_creator': CREATOR_F, 'goto_creator_male': CREATOR, 'goto_closet': CLOSET_F, 'goto_closet_male': CLOSET,
    'goto_marketplace': BAG, 'goto_saveandexit': DOOR, 'awardables': TROPHY, 'photobooth': CAMERA,
    'goto_startover': STARTOVER, 'goto_take_control': PUPPET,
    'hair': HAIR, 'eyes': EYE, 'eye_and_eyebrow': brow(26) + scale(EYE, .84, 7, 22), 'mouth_and_chin': CHIN,
    'eyebrows': brow(40) + scale(EYE, .62, 18, 44), 'ears': EAR, 'nose': NOSE, 'facial': FRECKLES, 'faceshape': SHAPE,
    'mouth_male': MOUTH_M, 'mouth': MOUTH, 'body': body(False), 'body_female': body(True),
    'facial_female': FRECKLES, 'facial_skin_male': SKIN, 'facial_hair_male': BEARD,
    'facial_hair_male_remove': BEARD, 'facial_skin_male_remove': SKIN,
    'colour_male': swatches(FACE, ('#e8c7a2', '#a86b3e', '#5b3420', '#2b1d18')),
    'colour_female': swatches(FACE, ('#e8646a', '#b9161a', '#9a2b30', '#3b2314')),
    'colour_eyes': swatches(EYE, ('#4a90d9', '#4fa36a', '#7a5230', '#8b8f96')),
    'colour_eyebrows': swatches(brow(40) + scale(EYE, .62, 18, 44), ('#e2bd6a', '#8a4b22', '#3f2618', '#1c1716')),
    'colour_hair': swatches(HAIR, ('#e2bd6a', '#a8461e', '#4b2d1c', '#1c1716')),
    'colour_eye_shadow': CLOSED_EYE, 'colour_mouth': swatches(MOUTH, ('#e59aa0', '#d05560', '#a01f33', '#5f1a2a')),
    'colour_facial': BLUSH, 'colour_facial_hair_male': swatches(BEARD, ('#e2bd6a', '#a8461e', '#4b2d1c', '#1c1716')),
    'colour_palette_skin': PALETTE_SKIN,
    'tops': SHIRT, 'tops_female': SHIRT_F, 'hat': HAT, 'hat_female': HAT_F, 'bottoms': TROUSERS,
    'bottoms_female': TROUSERS_F, 'access': ACCESS, 'malecostume': COSTUME, 'femalecostume': COSTUME_F,
    'shoes': SHOE, 'carry': GUITAR, 'loadoutfit': outfit(SHIRT), 'loadoutfit_female': outfit(SHIRT_F),
    'glasses': GLASSES, 'earring': EARRING, 'watch': WATCH, 'ring': RING, 'gloves': GLOVE, 'gloves_female': GLOVE_F,
}
# square "wear nothing here" tiles
REMOVE = {
    'remove_eyeshadow': CLOSED_EYE, 'remove_earring': EARRING, 'remove_facial_hair': BEARD, 'remove_facial': FRECKLES,
    'remove_facial_male': SKIN, 'remove_glasses': GLASSES, 'remove_gloves': GLOVE, 'remove_hat': HAT,
    'remove_hat_female': HAT_F, 'remove_ring': RING, 'remove_watch': WATCH, 'remove_carry': GUITAR,
}
