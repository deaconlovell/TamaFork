// The dashboard's tip card (spec 13.1): "why you might feel this way", then other good-to-knows.
// General information, not medical advice. A tip shows when its phase is today's phase (0 = any) and,
// if it names an item, when that item was logged today or yesterday or is coming up.
// Keep each to about 150 characters: the card shows six short lines.
#pragma once
#include "checkin.h"

struct CycleTip { uint8_t phase; int16_t item; const char *text; };
#define TIP_ANY_ITEM -1

static const CycleTip CYCLE_TIPS[] = {
  // ---- why you might feel this way, by phase
  {PH_MENSTRUAL, TIP_ANY_ITEM, "Oestrogen and progesterone are at their lowest now, which can leave you tired, achy and a bit flat. It usually lifts as the period ends."},
  {PH_MENSTRUAL, TIP_ANY_ITEM, "Cramps come from prostaglandins, chemicals that make the womb squeeze. They peak in the first day or two."},
  {PH_MENSTRUAL, TIP_ANY_ITEM, "Losing blood can lower your iron. Iron-rich food (greens, beans, red meat) with vitamin C helps it soak in."},
  {PH_MENSTRUAL, TIP_ANY_ITEM, "Gentle movement, like a walk or a stretch, can ease cramps and lift your mood. Rest counts too."},
  {PH_FOLLICULAR, TIP_ANY_ITEM, "Oestrogen is climbing, which often brings more energy, a brighter mood and a sharper mind. A good time to start things."},
  {PH_FOLLICULAR, TIP_ANY_ITEM, "Many people feel more social and curious now, as rising oestrogen nudges serotonin and dopamine up."},
  {PH_FOLLICULAR, TIP_ANY_ITEM, "Your body handles harder workouts well in this phase, and tends to recover faster."},
  {PH_OVULATORY, TIP_ANY_ITEM, "Oestrogen peaks and a burst of LH releases an egg. Energy, confidence and sex drive are often at their highest."},
  {PH_OVULATORY, TIP_ANY_ITEM, "Clear, stretchy discharge like egg white is a sign ovulation is close. Logging it helps the device learn your timing."},
  {PH_OVULATORY, TIP_ANY_ITEM, "A twinge on one side low in the belly around now is common: it's called mittelschmerz, ovulation pain."},
  {PH_LUTEAL, TIP_ANY_ITEM, "Progesterone rises after ovulation. It's calming at first, but can make you sleepy, hungrier and a bit bloated."},
  {PH_LUTEAL, TIP_ANY_ITEM, "In the last days before a period both hormones drop fast. That fall is behind most PMS: low mood, irritability, tears."},
  {PH_LUTEAL, TIP_ANY_ITEM, "Your body burns a little more energy now, so bigger appetite and cravings are real, not a lack of willpower."},
  {PH_LUTEAL, TIP_ANY_ITEM, "Body temperature runs slightly higher after ovulation, which can make sleep lighter. A cooler room helps."},
  {PH_LUTEAL, TIP_ANY_ITEM, "Being kinder to yourself in the days before a period is smart planning, not giving up. Lighter plans can help."},
  // ---- why: by item
  {0, CK_CRAMPS, "Heat on the belly relaxes the womb's muscle. Anti-inflammatory pain relief works best taken early, as cramps start."},
  {0, CK_SEVERE, "Pain that pain relief can't touch is worth telling a doctor about: it can point to things like endometriosis."},
  {0, CK_BIGCLOTS, "Clots bigger than a quarter, often, are worth mentioning to a doctor, especially with heavy flow or tiredness."},
  {0, CK_HEADACHE, "The drop in oestrogen just before a period is a common headache trigger. Water, food and sleep on time can soften it."},
  {0, CK_MIGRAINE, "Menstrual migraines follow the oestrogen drop, so they tend to land at the same point each cycle. Your patterns can warn you."},
  {0, CK_BLOAT, "Hormone shifts make the body hold on to water and slow digestion. Less salt and more water can help, oddly enough."},
  {0, CK_CRAVINGS, "Cravings in the luteal phase are linked to dipping serotonin: sugar and carbs give it a quick lift."},
  {0, CK_FATIGUE, "Low energy can follow progesterone before a period and low iron during it. Both pass, so go easy on yourself."},
  {0, CK_INSOMNIA, "Falling progesterone before a period can break up sleep. A cool, dark room and a steady bedtime help most."},
  {0, CK_TENDER, "Breast tenderness comes from progesterone and oestrogen swelling the tissue. It usually eases once the period starts."},
  {0, CK_ACNE, "Before a period oestrogen falls while testosterone stays steady, which can mean more oil and spots on the jaw and chin."},
  {0, CK_DIARRHEA, "The prostaglandins that cause cramps can also speed up the gut, so loose stools at the start of a period are common."},
  {0, CK_CONSTIP, "Progesterone slows the gut after ovulation, which can bring constipation. Fibre, water and moving help."},
  {0, CK_NAUSEA, "Prostaglandins can upset the stomach too. Small, plain meals and ginger can settle it."},
  {0, CK_HOTFLASH, "Hormone swings can upset the body's thermostat for a while. Layers you can peel off help."},
  {0, CK_SWINGS, "Mood swings follow the hormones' ups and downs, especially their fast fall before a period. It's chemistry, not character."},
  {0, CK_IRRITABLE, "Irritability before a period is common: falling hormones lower serotonin, which keeps patience topped up."},
  {0, CK_LOW, "A low mood that comes and goes with the cycle is common. If it's heavy every month, PMDD is worth asking a doctor about."},
  {0, CK_DEPRESSED, "If low moods arrive like clockwork before periods, that pattern is useful to show a doctor: PMDD is treatable."},
  {0, CK_ANXIOUS, "Anxiety can rise in the late luteal phase as progesterone's calming effect wears off."},
  {0, CK_FOG, "Brain fog before a period is real: hormone dips affect focus. Lists and fewer tasks at once help."},
  {0, CK_DRIVEUP, "A higher sex drive around ovulation is the body's design: oestrogen and testosterone peak together."},
  {0, CK_OVPAIN, "One-sided pain mid-cycle is usually ovulation. Logging it helps the device pin down when you ovulate."},
  {0, CK_MIDSPOT, "Light spotting mid-cycle can come with ovulation as oestrogen dips briefly. Logging it helps place ovulation."},
  {0, CK_ADHD, "Falling oestrogen before a period lowers dopamine, so ADHD medication can feel weaker then. Worth tracking."},
  {0, CK_SELFHARM, "These thoughts are serious and deserve support. If they come with your cycle, a doctor can help with that pattern."},
  {0, CK_PERIODFLU, "\"Period flu\" is a real thing: prostaglandins can bring aches, chills and tiredness at the start of a period."},
  // ---- good to know
  {0, TIP_ANY_ITEM, "The more days you check in, the better the predictions get. Even a quick \"nothing today\" helps."},
  {0, TIP_ANY_ITEM, "Cycles of 21 to 35 days are typical, and it's normal for yours to vary by a few days."},
};
static const int CYCLE_TIP_COUNT = sizeof(CYCLE_TIPS) / sizeof(CYCLE_TIPS[0]);
