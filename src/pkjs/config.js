/*
 * config.js — Clay definition of the settings page.
 *
 * Each messageKey must also be listed in package.json and is read on the
 * watch in src/c/settings.c. Select values are sent as strings and parsed
 * there, so the numbers here must match the enums in theme.h / settings.h.
 * WEATHER_INTERVAL is also read by index.js, from Clay's stored settings:
 * it is how often the phone looks the weather up. The watch only takes
 * from it whether there is a cloud at all ('0' is never).
 */

module.exports = [
  { type: 'heading', defaultValue: 'Initiative' },

  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Look' },
      {
        type: 'select', messageKey: 'THEME', label: 'Theme', defaultValue: '0',
        options: [
          { label: 'Parchment', value: '0' },
          { label: 'Midnight', value: '1' },
          { label: 'Blood Moon', value: '2' },
          { label: 'Frostfell', value: '3' }
        ]
      },
      {
        type: 'select', messageKey: 'DICE_STYLE', label: 'Dice', defaultValue: '0',
        description: 'Match the theme, or pick a set of your own.',
        options: [
          { label: 'Match theme', value: '0' },
          { label: 'Bone', value: '1' },
          { label: 'Silver', value: '2' },
          { label: 'Ice', value: '3' },
          { label: 'Obsidian', value: '4' },
          { label: 'Ruby', value: '5' },
          { label: 'Sapphire', value: '6' },
          { label: 'Emerald', value: '7' }
        ]
      },
      {
        type: 'select', messageKey: 'FAMILIAR', label: 'Familiar', defaultValue: '0',
        description: 'Sits on the banner while your phone is connected; it fades when the phone is away.',
        options: [
          { label: 'Raven', value: '0' },
          { label: 'Owl', value: '1' },
          { label: 'Cat', value: '2' },
          { label: 'Bat', value: '3' },
          { label: 'Fox', value: '4' },
          { label: 'Frog', value: '5' }
        ]
      },
      {
        type: 'select', messageKey: 'ADVENTURER', label: 'Adventurer', defaultValue: '0',
        description: 'Walks the trail as your steps add up.',
        options: [
          { label: 'Mage', value: '0' },
          { label: 'Fighter', value: '1' },
          { label: 'Ranger', value: '2' },
          { label: 'Rogue', value: '3' },
          { label: 'Cleric', value: '4' },
          { label: 'Bard', value: '5' }
        ]
      }
    ]
  },

  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Rolling' },
      {
        type: 'radiogroup', messageKey: 'AUTO_ROLL', label: 'Throw the dice automatically', defaultValue: '0',
        description: 'A throw sends all three dice across the tray. Otherwise a die that changes just tips onto its new face. Throwing every minute uses more battery.',
        options: [
          { label: 'Never', value: '0' },
          { label: 'Every hour', value: '1' },
          { label: 'Every minute', value: '2' }
        ]
      },
      {
        type: 'toggle', messageKey: 'ROLL_ON_SHAKE', label: 'Roll the dice when I flick my wrist', defaultValue: true
      },
      {
        type: 'toggle', messageKey: 'FLICK_D20', label: 'Roll a random D20 first', defaultValue: true,
        description: 'On a flick, a D20 rolls a random 1\u201320 and shows it for a moment before the dice roll to the time. Needs the toggle above.'
      },
      {
        type: 'toggle', messageKey: 'LOW_POWER', label: 'Stop rolling when the battery is low', defaultValue: true,
        description: 'Below 20% the dice change without rolling and a flick does nothing, until the watch is on its charger.'
      }
    ]
  },

  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Scene' },
      { type: 'text', defaultValue: 'Steps and battery are always there. The rest can be left out, and is left out by itself while there is nothing to show.' },
      {
        type: 'radiogroup', messageKey: 'HEART_RATE', label: 'Heart rate', defaultValue: '0',
        description: 'The watch decides when to measure: its own Health setting, and all through a workout. "Any change" follows each reading while it does, a couple of seconds apart.',
        options: [
          { label: 'Max once per minute', value: '0' },
          { label: 'Any change', value: '1' },
          { label: 'Hide', value: '2' }
        ]
      },
      {
        type: 'select', messageKey: 'WEATHER_INTERVAL', label: 'Weather', defaultValue: '30',
        description: 'How often the phone looks it up. It tells the watch only when it has changed.',
        options: [
          { label: 'Hide', value: '0' },
          { label: 'Every 15 minutes', value: '15' },
          { label: 'Every 30 minutes', value: '30' },
          { label: 'Every hour', value: '60' },
          { label: 'Every 2 hours', value: '120' },
          { label: 'Every 4 hours', value: '240' }
        ]
      },
      {
        type: 'toggle', messageKey: 'SHOW_SLEEP', label: 'Last night\'s sleep', defaultValue: true,
        description: 'Hours slept, in the smoke over the first camp.'
      }
    ]
  },

  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Units' },
      {
        type: 'radiogroup', messageKey: 'HOUR_MODE', label: 'Hour die', defaultValue: '0',
        description: '24-hour time always rolls a D20.',
        options: [
          { label: 'Follow watch setting', value: '0' },
          { label: '12-hour (D12)', value: '1' },
          { label: '24-hour (D20)', value: '2' }
        ]
      },
      {
        type: 'toggle', messageKey: 'ALWAYS_D20', label: 'Use a D20 for 12-hour time', defaultValue: false,
        description: 'Shows the hour on a D20 instead of a D12.'
      },
      {
        type: 'radiogroup', messageKey: 'TEMP_UNIT', label: 'Temperature', defaultValue: '0',
        options: [
          { label: 'Celsius (°C)', value: '0' },
          { label: 'Fahrenheit (°F)', value: '1' }
        ]
      },
      {
        type: 'radiogroup', messageKey: 'DISTANCE_UNIT', label: 'Journey', defaultValue: '0',
        options: [
          { label: 'Steps', value: '0' },
          { label: 'Kilometres', value: '1' },
          { label: 'Miles', value: '2' }
        ]
      },
      {
        type: 'slider', messageKey: 'STEP_GOAL', label: 'Daily step goal',
        defaultValue: 10000, min: 1000, max: 30000, step: 500
      }
    ]
  },

  { type: 'submit', defaultValue: 'Save' }
];
