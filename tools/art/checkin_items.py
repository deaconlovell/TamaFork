"""The daily check-in's tiles (spec 12): categories, items, labels, feelings and icon prompts.

    python3 tools/art/checkin_items.py           -> firmware/tama/checkin_items.h
    python3 tools/art/checkin_items.py prompts   -> the PixelLab prompts, one per line (icon key | prompt)

RULE: a saved check-in stores items by their number, so NEVER reorder or delete items.
Add new ones at the end of the ITEMS list (any category) and retire old ones with hidden=True.

Labels go on 68-pixel tiles: keep them to about 10 characters. The full text shows under the grid.
Feelings (spec 12.3) are the pet's moods: Happy Sad Angry Anxious Calm Excited Tired Bored Grateful Stressed Loved Meh.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'firmware', 'tama', 'checkin_items.h')
FEELINGS = ['Happy', 'Sad', 'Angry', 'Anxious', 'Calm', 'Excited', 'Tired', 'Bored', 'Grateful', 'Stressed', 'Loved', 'Meh']

# Single-choice screens: (icon key, label, full text, icon prompt)
FLOW = [
    ('flow0', 'None', 'No bleeding today', 'white daisy flower'),
    ('flow1', 'Spotting', 'Spotting or light bleeding', 'one tiny pink droplet'),
    ('flow2', 'Light', 'Light flow', 'one small red droplet'),
    ('flow3', 'Medium', 'Medium flow', 'two red droplets'),
    ('flow4', 'Heavy', 'Heavy flow', 'three big red droplets'),
    ('flow5', 'Flooding', 'Flooding: soaking a pad or tampon every hour', 'red ocean wave splash'),
]
DISCHARGE = [
    ('dis0', 'None', 'No discharge to note', 'white daisy flower'),
    ('dis1', 'Dry', 'Dry', 'cracked dry desert ground tile'),
    ('dis2', 'Sticky', 'Sticky', 'honey dripping from a honey dipper'),
    ('dis3', 'Creamy', 'Creamy', 'dollop of white whipped cream'),
    ('dis4', 'Watery', 'Watery', 'clear blue water splash'),
    ('dis5', 'Egg-white', 'Egg-white (clear and stretchy)', 'cracked egg with clear egg white'),
]

# Categories: (key, label, full text, screen, icon prompt). screen: bleed = popped up under the flow tiles.
CATS = [
    ('bleed', 'Bleeding', 'More about the bleeding', 'bleed', 'red blood droplet with a sparkle'),
    ('pain', 'Pain', 'Pain and tenderness', 'body', 'red lightning bolt zigzag'),
    ('head', 'Head', 'Head and nerves', 'body', 'pink brain'),
    ('gut', 'Digestion', 'Digestion', 'body', 'pink stomach organ'),
    ('appetite', 'Appetite', 'Appetite and weight', 'body', 'fork and knife crossed'),
    ('chest', 'Chest', 'Breasts and chest', 'body', 'pink heart shaped locket'),
    ('swell', 'Swelling', 'Swelling and fluid', 'body', 'blue water droplet with a puffy outline'),
    ('skin', 'Skin, hair', 'Skin and hair', 'body', 'pink hand mirror'),
    ('energy', 'Sleep', 'Energy and sleep', 'body', 'crescent moon with zz'),
    ('temp', 'Temp', 'Temperature', 'body', 'red thermometer'),
    ('muscle', 'Muscles', 'Muscles and joints', 'body', 'blue dumbbell'),
    ('mouth', 'Mouth', 'Mouth, nose and throat', 'body', 'pink smiling lips'),
    ('intimate', 'Intimate', 'Vaginal and reproductive', 'body', 'pink flower bud'),
    ('flare', 'Flare-ups', 'Flare-ups of existing conditions', 'body', 'orange campfire flame'),
    ('other', 'Other', 'Other body things', 'body', 'purple question mark'),
    ('mood', 'Mood', 'Mood', 'mind', 'rainbow over a small cloud'),
    ('anxiety', 'Anxiety', 'Anxiety and stress', 'mind', 'grey storm cloud'),
    ('think', 'Thinking', 'Thinking and focus', 'mind', 'yellow light bulb'),
    ('self', 'Self-image', 'Self-perception', 'mind', 'round mirror with a sparkle'),
    ('social', 'Social', 'Social and relationships', 'mind', 'two speech bubbles'),
    ('motiv', 'Motivation', 'Motivation and energy', 'mind', 'red flag on a pole'),
    ('senses', 'Senses', 'Sensory and nervous system', 'mind', 'pink headphones'),
    ('serious', 'Serious', 'Less common, more serious', 'mind', 'purple shield'),
    ('pme', 'Conditions', 'Existing conditions worse before a period', 'mind', 'clipboard with a heart'),
]

# Items: (category, icon key, label, full text, feeling or None, icon prompt)
ITEMS = [
    # Bleeding extras (shown when the flow is not None)
    ('bleed', 'clots', 'Clots', 'Blood clots', None, 'cluster of small dark red blobs'),
    ('bleed', 'bigclots', 'Big clots', 'Clots larger than a quarter', None, 'big dark red blob next to a silver coin'),
    ('bleed', 'brown', 'Brown', 'Brown or dark blood', None, 'brown droplet'),
    ('bleed', 'aftersex', 'After sex', 'Bleeding after sex', None, 'red droplet beside two small pink hearts'),
    ('bleed', 'midspot', 'Mid-cycle', 'Mid-cycle spotting around ovulation', None, 'tiny pink droplet on a calendar page'),
    # Pain
    ('pain', 'cramps', 'Cramps', 'Cramps in the lower belly', None, 'hot water bottle'),
    ('pain', 'pelvic', 'Pelvic', 'Pelvic pain or pressure', None, 'pink pelvis bone with red throb lines'),
    ('pain', 'backpain', 'Low back', 'Lower back pain', None, 'spine bones with red glow at the bottom'),
    ('pain', 'legpain', 'Legs', 'Pain spreading down the thighs or legs', None, 'leg with red zigzag lines'),
    ('pain', 'ovpain', 'Ovulation', 'Ovulation pain (one side, mid-cycle)', None, 'small egg with a red spark on one side'),
    ('pain', 'sexpain', 'Sex pain', 'Pain during sex', None, 'pink heart with a bandage'),
    ('pain', 'poopain', 'Pooping', 'Pain when pooping', None, 'toilet with red throb lines'),
    ('pain', 'peepain', 'Peeing', 'Pain when peeing', None, 'yellow droplet with a red spark'),
    ('pain', 'rectal', 'Rectal', 'Rectal pain', None, 'red throbbing target circle'),
    ('pain', 'hippain', 'Hip, groin', 'Hip or groin pain', None, 'hip joint bone with red sparks'),
    ('pain', 'shoulder', 'Shoulder', 'Pain under the shoulder blade or in the shoulder', None, 'shoulder blade bone with a red spark'),
    ('pain', 'severe', 'Severe', "Severe pain that pain relievers don't help", None, 'broken pill capsule with a red burst'),
    # Head and nerves
    ('head', 'headache', 'Headache', 'Headache', None, 'head silhouette with red throbbing lines'),
    ('head', 'migraine', 'Migraine', 'Menstrual migraine (with or without aura)', None, 'head silhouette with purple zigzag aura'),
    ('head', 'dizzy', 'Dizzy', 'Dizziness or lightheadedness', None, 'purple swirl spiral with little stars'),
    ('head', 'faint', 'Fainting', 'Fainting or nearly fainting', None, 'white feather falling'),
    ('head', 'tingle', 'Tingling', 'Tingling or numbness in hands or feet', None, 'open hand with small sparkles'),
    ('head', 'lightsens', 'Glare', 'Sensitivity to light or sound', None, 'dark sunglasses'),
    ('head', 'tinnitus', 'Ears ring', 'Ringing in the ears', None, 'pink ear with sound waves'),
    ('head', 'clumsy', 'Clumsy', 'Feeling clumsy or uncoordinated', None, 'yellow banana peel'),
    # Digestion
    ('gut', 'bloat', 'Bloating', 'Bloating', None, 'round inflated pink balloon'),
    ('gut', 'gas', 'Gas', 'Gas', None, 'small green cloud puff'),
    ('gut', 'nausea', 'Nausea', 'Nausea', None, 'green wobbly swirl'),
    ('gut', 'vomit', 'Vomiting', 'Vomiting', None, 'small blue bucket'),
    ('gut', 'diarrhea', 'Loose', 'Diarrhea or loose stools', None, 'toilet paper roll with motion lines'),
    ('gut', 'constip', 'Blocked', 'Constipation', None, 'brown cork stopper'),
    ('gut', 'heartburn', 'Heartburn', 'Heartburn or acid reflux', None, 'small flame inside a red heart'),
    ('gut', 'upset', 'Upset', 'Stomach upset or indigestion', None, 'pink stomach with a swirl'),
    # Appetite and weight
    ('appetite', 'cravings', 'Cravings', 'Food cravings (sweet, salty, carbs, chocolate)', None, 'chocolate bar with a bite taken'),
    ('appetite', 'hungrier', 'Hungrier', 'More appetite', None, 'fork and spoon with a plus sign'),
    ('appetite', 'nohunger', 'No hunger', 'Less appetite', None, 'empty white plate'),
    ('appetite', 'waterwt', 'Water wt', 'Short-term weight gain from water retention', None, 'bathroom scale with a water drop'),
    ('appetite', 'thirsty', 'Thirsty', 'Feeling thirstier', None, 'glass of water with a sparkle'),
    # Breasts and chest
    ('chest', 'tender', 'Tender', 'Breast tenderness or soreness', None, 'pink bra with a red spark'),
    ('chest', 'fullness', 'Swollen', 'Breast swelling or fullness', None, 'two round pink balloons'),
    ('chest', 'lumpy', 'Lumpy', 'Lumpy breast tissue', None, 'pink circle with small bumps'),
    ('chest', 'nipple', 'Nipples', 'Nipple sensitivity', None, 'pink dot with star sparkles'),
    ('chest', 'palpit', 'Racing', 'Heart palpitations or racing heart', None, 'red heart with speed lines'),
    ('chest', 'breath', 'Breath', 'Shortness of breath', None, 'pink lungs with a small cloud'),
    # Swelling and fluid
    ('swell', 'puffy', 'Puffy', 'Swelling in the hands, feet, ankles or face', None, 'puffy swollen pink hand'),
    ('swell', 'tight', 'Tight ring', 'Rings or shoes feeling tight', None, 'gold ring squeezed tight'),
    ('swell', 'peemore', 'Pee more', 'Peeing more often', None, 'toilet with a small clock'),
    ('swell', 'leak', 'Leaking', 'Leaking urine', None, 'yellow droplet escaping from a cup'),
    # Skin and hair
    ('skin', 'acne', 'Acne', 'Acne or breakouts (often on the jaw and chin)', None, 'peach skin patch with red spots'),
    ('skin', 'oily', 'Oily', 'Oily skin', None, 'shiny golden oil drop'),
    ('skin', 'dryskin', 'Dry skin', 'Dry skin', None, 'cracked flaky brown leaf'),
    ('skin', 'itchy', 'Itchy', 'Itchy skin', None, 'hand scratching with small lines'),
    ('skin', 'rash', 'Rash', 'Rashes or hives', None, 'red bumpy patch'),
    ('skin', 'coldsore', 'Cold sore', 'Cold sores flaring up', None, 'pink lips with a small blister'),
    ('skin', 'eczema', 'Eczema', 'Eczema or psoriasis flaring up', None, 'red scaly patch'),
    ('skin', 'bruise', 'Bruising', 'Bruising more easily', None, 'purple bruise blot'),
    ('skin', 'hair', 'Hair', 'Hair changes: greasier, shedding, or thinning', None, 'pink hairbrush with loose hairs'),
    # Energy and sleep
    ('energy', 'fatigue', 'Fatigue', 'Fatigue or low energy', 'Tired', 'red low battery'),
    ('energy', 'insomnia', 'Insomnia', 'Insomnia', 'Tired', 'wide open eye with a crescent moon'),
    ('energy', 'oversleep', 'Oversleep', 'Sleeping too much', 'Tired', 'cozy bed with many zz'),
    ('energy', 'brokensleep', 'Broken', 'Restless or broken sleep', 'Tired', 'cracked pillow'),
    ('energy', 'dreams', 'Dreams', 'Vivid dreams or nightmares', None, 'thought cloud with stars'),
    ('energy', 'sleepy', 'Sleepy', 'Daytime sleepiness', 'Tired', 'yawning sun with zz'),
    # Temperature
    ('temp', 'hotflash', 'Hot flash', 'Hot flashes', None, 'orange flame'),
    ('temp', 'nightsweat', 'Sweats', 'Night sweats', None, 'crescent moon with sweat drops'),
    ('temp', 'chills', 'Chills', 'Chills', None, 'blue snowflake'),
    ('temp', 'fever', 'Feverish', 'Feeling feverish or running a low fever', None, 'thermometer with red top'),
    # Muscles and joints
    ('muscle', 'aches', 'Aches', 'Muscle aches', None, 'flexed arm with red sparks'),
    ('muscle', 'joints', 'Joints', 'Joint pain or stiffness', None, 'knee joint bone'),
    ('muscle', 'heavylegs', 'Heavy legs', 'Heavy or achy legs', None, 'grey iron weight'),
    ('muscle', 'restlegs', 'Restless', 'Restless legs', None, 'pink sneaker with motion lines'),
    ('muscle', 'weak', 'Weakness', 'Muscle weakness', None, 'wilted drooping tulip'),
    # Mouth, nose and throat
    ('mouth', 'gums', 'Gums', 'Sore or bleeding gums', None, 'white tooth with red gum'),
    ('mouth', 'ulcer', 'Ulcers', 'Mouth ulcers or canker sores', None, 'pink lips with a white spot'),
    ('mouth', 'stuffy', 'Stuffy', 'Stuffy nose or allergies getting worse', None, 'tissue box'),
    ('mouth', 'asthmaw', 'Asthma', 'Asthma getting worse', None, 'blue inhaler'),
    ('mouth', 'throat', 'Throat', 'Sore throat', None, 'striped scarf'),
    ('mouth', 'voice', 'Voice', 'Change in voice', None, 'microphone with a wavy line'),
    # Vaginal and reproductive
    ('intimate', 'vdry', 'Dryness', 'Vaginal dryness', None, 'dry cracked pink flower'),
    ('intimate', 'vitch', 'Itching', 'Vaginal itching or irritation', None, 'small red itch sparks'),
    ('intimate', 'smell', 'Smell', 'Unusual smell', None, 'nose with wavy green smell lines'),
    ('intimate', 'driveup', 'Drive high', 'Higher sex drive', None, 'pink heart with an up arrow'),
    ('intimate', 'drivedown', 'Drive low', 'Lower sex drive', None, 'pink heart with a down arrow'),
    ('intimate', 'arousal', 'Arousal', 'Arousal changes', None, 'pink heart with a swirl'),
    # Flare-ups of existing conditions
    ('flare', 'seizure', 'Seizures', 'Seizures (catamenial epilepsy)', None, 'pink brain with a lightning bolt'),
    ('flare', 'ibs', 'IBS', 'IBS symptoms', None, 'pink coiled intestine'),
    ('flare', 'migraines', 'Migraines', 'Migraines', None, 'head silhouette with purple lightning'),
    ('flare', 'asthma', 'Asthma', 'Asthma', None, 'pink lungs'),
    ('flare', 'allergy', 'Allergies', 'Allergies', None, 'flower blowing yellow pollen'),
    ('flare', 'sugar', 'Sugar', 'Low blood sugar or harder-to-control diabetes', None, 'glucose meter with a red drop'),
    ('flare', 'thyroid', 'Thyroid', 'Thyroid symptoms', None, 'pink butterfly shaped gland'),
    # Other
    ('other', 'pelvheavy', 'Heaviness', 'Feeling of heaviness in the pelvis', None, 'small iron anchor'),
    ('other', 'periodflu', 'Period flu', 'Feeling generally unwell or flu-like ("period flu")', None, 'thermometer and tissue'),
    ('other', 'eyes', 'Eyes', 'Eyes: dry or blurry vision, trouble with contacts', None, 'blue eye with a blur'),
    ('other', 'unsteady', 'Unsteady', 'Feeling unsteady or "off"', None, 'wobbly spinning top'),
    # Mood
    ('mood', 'swings', 'Swings', 'Mood swings', 'Stressed', 'playground swing'),
    ('mood', 'irritable', 'Irritable', 'Irritability', 'Angry', 'spiky green cactus'),
    ('mood', 'temper', 'Temper', 'Anger or a short temper', 'Angry', 'erupting volcano'),
    ('mood', 'low', 'Low', 'Sadness or feeling low', 'Sad', 'small rain cloud'),
    ('mood', 'depressed', 'Depressed', 'Depressed mood', 'Sad', 'dark grey heavy cloud'),
    ('mood', 'hopeless', 'Hopeless', 'Hopelessness', 'Sad', 'wilted grey flower'),
    ('mood', 'numb', 'Numb', 'Feeling numb, flat or empty', 'Meh', 'empty glass'),
    ('mood', 'teary', 'Teary', 'Teariness or crying easily', 'Sad', 'big blue teardrop'),
    ('mood', 'euphoric', 'Euphoric', 'Euphoria or an unusually high mood', 'Excited', 'rocket with sparkles'),
    ('mood', 'happy', 'Happy', 'Feeling happy', 'Happy', 'smiling sun'),
    ('mood', 'calm', 'Calm', 'Feeling calm', 'Calm', 'calm teal wave'),
    ('mood', 'confident', 'Confident', 'Feeling confident', 'Happy', 'golden crown'),
    # Anxiety and stress
    ('anxiety', 'anxious', 'Anxious', 'Anxiety', 'Anxious', 'grey storm cloud with rain'),
    ('anxiety', 'onedge', 'On edge', 'Tension or feeling "on edge"', 'Anxious', 'tightrope with a balance pole'),
    ('anxiety', 'panic', 'Panic', 'Panic attacks', 'Anxious', 'ringing red alarm bell'),
    ('anxiety', 'restless', 'Restless', 'Restlessness', 'Anxious', 'bouncing red ball'),
    ('anxiety', 'overwhelm', 'Overwhelm', 'Feeling overwhelmed', 'Stressed', 'tall wobbly stack of papers'),
    ('anxiety', 'startled', 'Startled', 'Hypervigilance or being easily startled', 'Anxious', 'jack in the box'),
    ('anxiety', 'worry', 'Worrying', 'Excessive worrying or racing thoughts', 'Anxious', 'tangled pink yarn ball'),
    # Thinking and focus
    ('think', 'fog', 'Brain fog', 'Brain fog', 'Tired', 'pink brain in a grey fog cloud'),
    ('think', 'focus', 'Focus', 'Trouble concentrating', 'Meh', 'target with an arrow missing it'),
    ('think', 'forget', 'Forgetful', 'Forgetfulness or memory lapses', 'Meh', 'sticky note with a question mark'),
    ('think', 'indecisive', 'Undecided', 'Indecisiveness', 'Meh', 'signpost pointing two ways'),
    ('think', 'slow', 'Slow', 'Slower thinking or reactions', 'Tired', 'snail'),
    ('think', 'words', 'Words', 'Trouble finding words', 'Meh', 'speech bubble with three dots'),
    # Self-perception
    ('self', 'esteem', 'Esteem', 'Low self-esteem', 'Sad', 'deflated balloon'),
    ('self', 'bodyimg', 'Body', 'Feeling unattractive or bad about your body', 'Sad', 'cracked hand mirror'),
    ('self', 'guilty', 'Guilty', 'Feeling unworthy or guilty', 'Sad', 'dropped ice cream cone'),
    ('self', 'rejection', 'Rejection', 'Sensitivity to rejection or criticism', 'Sad', 'envelope with a red cross'),
    ('self', 'nocontrol', 'No control', 'Feeling out of control', 'Stressed', 'spinning grey tornado'),
    ('self', 'notme', 'Not me', 'Feeling like "not yourself"', 'Meh', 'theatre mask'),
    # Social and relationships
    ('social', 'alone', 'Alone', 'Wanting to be alone or pulling away', 'Meh', 'closed wooden door'),
    ('social', 'arguing', 'Arguing', 'Conflict with others or arguing more', 'Angry', 'two crossed swords'),
    ('social', 'disconnect', 'Distant', 'Feeling disconnected from others', 'Sad', 'unplugged power plug'),
    ('social', 'misunder', 'Misread', 'Feeling misunderstood', 'Sad', 'speech bubble with a question mark'),
    ('social', 'closeness', 'Closeness', 'Needing more closeness or reassurance', 'Loved', 'teddy bear hugging a heart'),
    # Motivation and energy
    ('motiv', 'lowmotiv', 'No oomph', 'Low motivation', 'Meh', 'deflated soccer ball'),
    ('motiv', 'nointerest', 'Bored', 'Losing interest in usual activities', 'Bored', 'dusty game controller'),
    ('motiv', 'procrast', 'Stalling', 'Procrastination', 'Bored', 'hourglass'),
    ('motiv', 'driven', 'Driven', 'Feeling extra productive or driven', 'Excited', 'checklist with gold stars'),
    # Sensory and nervous system
    ('senses', 'sensitive', 'Sensitive', 'Sensitivity to noise, light or touch', 'Stressed', 'ear muffs'),
    ('senses', 'overload', 'Overload', 'Sensory overload', 'Stressed', 'exploding firework'),
    ('senses', 'jumpy', 'Jumpy', 'Feeling jumpy', 'Anxious', 'metal spring coil'),
    # Less common, more serious
    ('serious', 'paranoia', 'Suspicious', 'Paranoia or suspicion', 'Anxious', 'magnifying glass with an eye'),
    ('serious', 'unreal', 'Unreal', 'Feeling unreal or detached from yourself', 'Meh', 'cute white ghost'),
    ('serious', 'intrusive', 'Intrusive', 'Intrusive thoughts', 'Anxious', 'thought bubble with thorns'),
    ('serious', 'ocd', 'OCD', 'OCD symptoms getting worse', 'Anxious', 'neatly stacked toy blocks'),
    ('serious', 'bipolar', 'Bipolar', 'Bipolar episodes or psychosis triggered or worsened by the cycle', 'Stressed', 'half sun half moon'),
    ('serious', 'binge', 'Bingeing', 'Binge eating or compulsive behavior', 'Stressed', 'open cookie jar'),
    ('serious', 'selfharm', 'Self-harm', 'Thoughts of self-harm or suicide', 'Sad', 'small bandage'),
    # Existing conditions worse before a period (PME)
    ('pme', 'pmedep', 'Low mood', 'Depression', 'Sad', 'grey cloud with a small raindrop'),
    ('pme', 'pmeanx', 'Anxiety', 'Anxiety disorders', 'Anxious', 'worried lightning cloud'),
    ('pme', 'adhd', 'ADHD', 'ADHD (medication often feels less effective)', None, 'colourful spinning pinwheel'),
    ('pme', 'ptsd', 'PTSD', 'PTSD', None, 'cracked blue shield'),
    ('pme', 'eating', 'Eating', 'Eating disorders', None, 'plate with fork and knife'),
    ('pme', 'pmebip', 'Bipolar', 'Bipolar disorder', None, 'sun and moon together'),
    # Added later (decision 133). New items go here, at the end, whatever their category: saved check-ins hold item numbers
    ('social', 'sociable', 'Sociable', 'Feeling sociable or wanting company', 'Happy', 'two smiling yellow round faces side by side'),
    ('self', 'impulsive', 'Impulsive', 'Feeling impulsive or acting without thinking', None, 'big red push button on a yellow base'),
]

# Follow-up questions (Ber, 2026-12-10: "tracking needs to be more granular"): ticking an item pops up a card
# with its questions. kind: sev = a 3-step strength (stored as 1..3), dial = 1 to 10 (stored as 1..10), one = pick
# one, many = pick any. The one/many answers of an item are stored as bits, question after question, so an item's
# question list, and each question's options, may only ever grow at the end (16 bits an item at most).
QUESTIONS = {
    'sev': ('How bad?', 'sev', ['Mild', 'Moderate', 'Severe']),
    'int': ('How strong?', 'sev', ['A little', 'Moderate', 'Strong']),
    'pain': ('How much, 1 to 10?', 'dial', [str(i) for i in range(1, 11)]),
    'kind': ('What kind?', 'many', ['Cramping', 'Sharp', 'Dull ache', 'Throbbing', 'Burning', 'Shooting', 'Pressure', 'Stabbing']),
    'side': ('Which side?', 'one', ['Left', 'Right', 'Both', 'Middle']),
    'help': ('What helped?', 'many', ['Heat', 'Pain relief', 'Rest', 'Moving', 'Nothing']),
    'headat': ('Where?', 'many', ['Forehead', 'Temples', 'One side', 'Back', 'Behind eyes', 'All over']),
    'headkind': ('What kind?', 'many', ['Throbbing', 'Pressing', 'Stabbing', 'Dull']),
    'aura': ('Along with it?', 'many', ['Aura', 'Nausea', 'Light hurts', 'Sound hurts']),
    'when': ('When?', 'many', ['Morning', 'Afternoon', 'Evening', 'Night']),
    'times': ('How often?', 'one', ['Once', '2 or 3 times', 'More']),
    'crave': ('What for?', 'many', ['Sweet', 'Salty', 'Carbs', 'Chocolate', 'Fatty', 'Spicy']),
    'sleep': ('What happened?', 'many', ['Falling asleep', 'Staying asleep', 'Woke early']),
    'swellat': ('Where?', 'many', ['Hands', 'Feet', 'Ankles', 'Face', 'Belly']),
    'acneat': ('Where?', 'many', ['Jaw, chin', 'Cheeks', 'Forehead', 'Back', 'Chest']),
    'hairkind': ('What changed?', 'many', ['Greasier', 'Shedding', 'Thinning']),
}
# Each item's questions. Not listed: body items ask 'sev', mind items 'int', bleeding extras nothing.
ITEM_QS = {
    'cramps': ['pain', 'kind', 'help'],
    'pelvic': ['pain', 'kind', 'side'], 'backpain': ['pain', 'kind', 'side'], 'legpain': ['pain', 'kind', 'side'],
    'ovpain': ['pain', 'kind', 'side'], 'hippain': ['pain', 'kind', 'side'], 'shoulder': ['pain', 'kind', 'side'],
    'sexpain': ['pain', 'kind'], 'poopain': ['pain', 'kind'], 'peepain': ['pain', 'kind'], 'rectal': ['pain', 'kind'],
    'severe': ['pain', 'kind', 'help'],
    'headache': ['pain', 'headat', 'headkind', 'help'],
    'migraine': ['pain', 'aura', 'headat', 'help'], 'migraines': ['pain', 'aura', 'headat', 'help'],
    'nausea': ['sev', 'when'], 'bloat': ['sev', 'when'], 'heartburn': ['sev', 'when'],
    'vomit': ['times'], 'diarrhea': ['sev', 'times'],
    'cravings': ['int', 'crave'],
    'insomnia': ['sev', 'sleep'], 'fatigue': ['sev', 'when'],
    'tender': ['sev', 'side'], 'fullness': ['sev', 'side'],
    'puffy': ['sev', 'swellat'], 'acne': ['sev', 'acneat'], 'hair': ['hairkind'],
    'hotflash': ['sev', 'times'], 'nightsweat': ['sev', 'times'], 'palpit': ['sev', 'when'],
    'panic': ['int', 'times'], 'anxious': ['int', 'when'],
}
CAT_SCREEN = {}  # filled below


def item_qs(it):
    if it[1] in ITEM_QS:
        return ITEM_QS[it[1]]
    scr = CAT_SCREEN[it[0]]
    return [] if scr == 'bleed' else ['sev'] if scr == 'body' else ['int']


# Other icons the check-in and dashboard use: (icon key, prompt)
EXTRA = [
    ('next', 'green arrow pointing right'),
    ('save', 'green tick in a circle'),
    ('checkin', 'clipboard with a pink tick'),
    ('pastdays', 'small calendar'),
    ('nudge', 'checkbox with a pink tick'),
    ('ph_menstrual', 'red droplet in a pink circle'),
    ('ph_follicular', 'small green sprout'),
    ('ph_ovulatory', 'shining golden sun'),
    ('ph_luteal', 'crescent moon with a star'),
    ('tip', 'lit candle'),
    ('pattern', 'magnifying glass over a small chart'),
    ('fertile', 'pink tulip flower'),
]


def check():
    cats = {c[0] for c in CATS}
    for k, (t, kind, opts) in QUESTIONS.items():
        assert kind in ('sev', 'dial', 'one', 'many') and opts and len(opts) <= 10, k
        assert kind != 'sev' or len(opts) == 3, k
    for it in ITEMS:
        qs = item_qs(it)
        assert len(qs) <= 4 and all(q in QUESTIONS for q in qs), it
        assert sum(1 for q in qs if QUESTIONS[q][1] in ('sev', 'dial')) <= 1, ('one strength per item', it)
        assert sum(len(QUESTIONS[q][2]) for q in qs if QUESTIONS[q][1] in ('one', 'many')) <= 16, ('too many answers', it)
    keys = set()
    for it in ITEMS:
        assert it[0] in cats, it
        assert it[4] is None or it[4] in FEELINGS, it
        assert len(it[2]) <= 11, ('label too long', it[2])
        assert it[1] not in keys, ('duplicate key', it[1])
        keys.add(it[1])
    assert len(ITEMS) <= 256


def cstr(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def icons():
    """Every icon key, in the order the icon table uses."""
    return ([f[0] for f in FLOW] + [d[0] for d in DISCHARGE] + ['cat_' + c[0] for c in CATS] +
            [i[1] for i in ITEMS] + [e[0] for e in EXTRA])


def prompts():
    p = {f[0]: f[3] for f in FLOW + DISCHARGE}
    p.update({'cat_' + c[0]: c[4] for c in CATS})
    p.update({i[1]: i[5] for i in ITEMS})
    p.update(dict(EXTRA))
    return [(k, p[k]) for k in icons()]


def header():
    order = icons()
    idx = {k: n for n, k in enumerate(order)}
    catIdx = {c[0]: n for n, c in enumerate(CATS)}
    o = ['// Generated by tools/art/checkin_items.py: do not edit by hand (spec 12).',
         '// Item numbers are stored in saved check-ins: the table only ever grows at the end.',
         '#pragma once', '#include <stdint.h>', '',
         f'#define CK_FLOW_COUNT {len(FLOW)}', f'#define CK_DIS_COUNT {len(DISCHARGE)}',
         f'#define CK_CAT_COUNT {len(CATS)}', f'#define CK_ITEM_COUNT {len(ITEMS)}',
         f'#define CK_ICON_COUNT {len(order)}', '']
    o.append('enum CkScreen : uint8_t { CK_SCR_BLEED, CK_SCR_BODY, CK_SCR_MIND };')
    o.append('struct CkChoice { const char *label, *full; uint8_t icon; };')
    o.append('struct CkCat { const char *label, *full; uint8_t screen, icon; };')
    o.append('struct CkItem { const char *label, *full; uint8_t cat, icon, feeling; };  // feeling: PetMood or 0xFF')
    o.append('')
    o.append('static const CkChoice CK_FLOW[] = {')
    o += [f'  {{{cstr(f[1])}, {cstr(f[2])}, {idx[f[0]]}}},' for f in FLOW] + ['};']
    o.append('static const CkChoice CK_DIS[] = {')
    o += [f'  {{{cstr(d[1])}, {cstr(d[2])}, {idx[d[0]]}}},' for d in DISCHARGE] + ['};']
    scr = {'bleed': 'CK_SCR_BLEED', 'body': 'CK_SCR_BODY', 'mind': 'CK_SCR_MIND'}
    o.append('enum : uint8_t {')
    o.append('  ' + ', '.join('CK_CAT_' + c[0].upper() for c in CATS))
    o.append('};')
    o.append('static const CkCat CK_CATS[] = {')
    o += [f'  {{{cstr(c[1])}, {cstr(c[2])}, {scr[c[3]]}, {idx["cat_" + c[0]]}}},' for c in CATS] + ['};']
    o.append('enum : uint8_t {')
    o += [f'  CK_{i[1].upper()},' for i in ITEMS]
    o.append('};')
    o.append('static const CkItem CK_ITEMS[] = {')
    for i in ITEMS:
        f = FEELINGS.index(i[4]) if i[4] else 0xFF
        o.append(f'  {{{cstr(i[2])}, {cstr(i[3])}, {catIdx[i[0]]}, {idx[i[1]]}, {f}}},')
    o.append('};')
    qkeys = list(QUESTIONS)
    o.append(f'#define CK_Q_COUNT {len(qkeys)}')
    o.append('enum CkQKind : uint8_t { CKQ_SEV, CKQ_DIAL, CKQ_ONE, CKQ_MANY };')
    o.append('struct CkQ { const char *title; uint8_t kind, n; const char *opt[10]; };')
    o.append('static const CkQ CK_QS[] = {')
    kinds = {'sev': 'CKQ_SEV', 'dial': 'CKQ_DIAL', 'one': 'CKQ_ONE', 'many': 'CKQ_MANY'}
    for k in qkeys:
        t, kind, opts = QUESTIONS[k]
        o.append(f'  {{{cstr(t)}, {kinds[kind]}, {len(opts)}, {{{", ".join(cstr(x) for x in opts)}}}}},  // {k}')
    o.append('};')
    o.append('// each item\'s questions (CK_QS indices), 0xFF = no more')
    o.append('static const uint8_t CK_ITEM_QS[][4] = {')
    for it in ITEMS:
        qs = [qkeys.index(q) for q in item_qs(it)] + [0xFF] * (4 - len(item_qs(it)))
        o.append(f'  {{{", ".join(str(q) for q in qs)}}},  // {it[1]}')
    o.append('};')
    o.append('enum : uint8_t {')
    o += [f'  CKI_{e[0].upper()} = {idx[e[0]]},' for e in EXTRA]
    o.append('};')
    return '\n'.join(o) + '\n'


CAT_SCREEN.update({c[0]: c[3] for c in CATS})

if __name__ == '__main__':
    check()
    if len(sys.argv) > 1 and sys.argv[1] == 'prompts':
        for k, p in prompts():
            print(f'{k}|{p}')
    else:
        with open(OUT, 'w', newline='\n') as f:
            f.write(header())
        print('wrote', os.path.normpath(OUT), len(ITEMS), 'items,', len(icons()), 'icons')
