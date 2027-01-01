const arrows = [['ArrowLeft', '←', 'Left'], ['ArrowRight', '→', 'Right']]
const orbit = [...arrows, ['ArrowUp', '↑', 'Up'], ['ArrowDown', '↓', 'Down']]
const tree = 'https://github.com/Fanorisky/CastrelEngine/tree/main/examples/'

// `keys` become on-screen buttons on touch devices.
export const games = {
  lentera: {
    title: 'Lentera', kind: '2D light and shadow', ratio: '16 / 9',
    text: 'Amber is solid in the light, violet only in the dark. Carry a swinging lantern through a cave where rocks throw soft shadows and hot air bends the view.',
    alt: 'A small figure with a glowing lantern in a dark cave, with long soft shadows behind the rocks',
    help: 'Arrow keys and Space, X to throw the lantern, Esc to switch effects',
    keys: [],
    run: 'rook run examples/lentera', source: tree + 'lentera', guide: '/guide/lighting-2d.html'
  },
  gust: {
    title: 'Gust', kind: '2D painted valley', ratio: '16 / 9',
    text: 'You are the wind. Draw gusts with a finger to carry one seed across a dry valley, and everything it passes comes into bloom.',
    alt: 'A dandelion seed drifts over painted hills that turn from straw to green and flowers behind it',
    help: 'Draw strokes behind the seed, or use the arrow keys',
    keys: [],
    run: 'rook run examples/gust', source: tree + 'gust'
  },
  mercusuar: {
    title: 'Mercusuar', kind: '3D night at sea', ratio: '16 / 9',
    text: 'Ships only sail where your light falls. Turn the lamp of a lighthouse and lead six of them past the rocks before the storm does.',
    alt: 'A lighthouse sweeps its beam over a moonlit bay as a sailing ship passes the rocks toward a harbor town',
    help: 'Drag to aim the light, or use the arrow keys',
    keys: [],
    run: 'rook run examples/mercusuar', source: tree + 'mercusuar'
  },
  chess: {
    title: 'Chess', kind: 'Two players', ratio: '16 / 9',
    text: 'A full game of chess for two people on one screen, with every rule from castling to draws by repetition.',
    alt: 'A wooden chess board in the middle of a game, with the list of moves beside it',
    help: 'Tap or drag a piece, U to undo, T to turn the board after each move, N for a new game',
    keys: [],
    run: 'rook run examples/chess', source: tree + 'chess'
  },
  swarm: {
    title: 'Swarm', kind: '100,000 sparks on the GPU', ratio: '16 / 9',
    text: 'A hundred thousand sparks chase the pointer. The graphics card moves and draws them all.',
    alt: 'A glowing swarm of tiny sparks curling through the dark',
    help: 'Hold the mouse button or a finger to lead the swarm',
    keys: [],
    run: 'rook run examples/swarm', source: tree + 'swarm', guide: '/guide/shaders-kernels.html'
  },
}

export const sampleGroups = [
  {
    title: '2D graphics', icon: 'image',
    samples: {
      sprites: {
        title: 'Sprites', text: 'Animate a sprite sheet and move it with an input map.',
        help: 'Left and Right to run, Space to jump', keys: [...arrows, ['Space', 'Jump', 'Jump']],
        modules: ['game', 'game.input']
      },
      shapes: {
        title: 'Shapes', text: 'Draw rectangles, circles, lines and polygons without image files.',
        help: 'Runs by itself', keys: [],
        modules: ['game', 'game.graphics']
      },
      'animation-clips': {
        title: 'Animation clips', text: 'Play named clips at different speeds, with pivots, tints and flips.',
        help: 'Space or click to turn around', keys: [],
        modules: ['game.sprites']
      },
      blending: {
        title: 'Blending', text: 'Compare alpha, additive and multiply blending with the same three colors.',
        help: 'Runs by itself', keys: [],
        modules: ['game.graphics']
      },
      sharpness: {
        title: 'Sharpness', text: 'Compare the default picture with a sharp interface and with everything sharp.',
        help: 'Click a tab, or Left and Right', keys: [],
        modules: ['game', 'game.graphics', 'game.ui']
      },
      clipping: {
        title: 'Clipping', text: 'Limit drawing to a rectangle to build a magnifier.',
        help: 'Hold the mouse button or a finger to move the lens', keys: [],
        modules: ['game.graphics']
      },
      fonts: {
        title: 'Fonts', text: 'Lay out TrueType text with line breaks, alignment and accents.',
        help: 'Drag to change the column width', keys: [],
        modules: ['game.text']
      },
      particles: {
        title: 'Particles', text: 'Emit sparks that change color and size over their lifetime.',
        help: 'Hold the mouse button or a finger to move the emitter', keys: [],
        modules: ['game.particles', 'game.graphics']
      },
      magic: {
        title: 'Magic', text: 'Soft particles with gradients, a burst, smoke and a trail.',
        help: 'Drag to lead the light, <kbd>Space</kbd> or click for a burst', keys: [['Space', 'Burst', 'Burst']],
        modules: ['game.particles', 'game.graphics']
      },
      filters: {
        title: 'Filters', text: 'Glow, shadow, outline, blur, color and masks on ordinary objects.',
        help: 'Runs by itself', keys: [],
        modules: ['game.filters', 'game.graphics']
      },
      'rich-text': {
        title: 'Rich text', text: 'Colors, two sizes and links in one paragraph that writes itself.',
        help: 'Click a blue word, <kbd>Space</kbd> to start over', keys: [['Space', 'Again', 'Again']],
        modules: ['game.richtext', 'game.text']
      }
    }
  },
  {
    title: 'Worlds', icon: 'map',
    samples: {
      camera: {
        title: 'Camera', text: 'Follow a ship smoothly, zoom in, and shake the view.',
        help: 'Left and Right to steer, Up to zoom, Space to shake', keys: [...arrows, ['ArrowUp', 'Zoom', 'Zoom'], ['Space', 'Shake', 'Shake']],
        modules: ['game.camera', 'game.math']
      },
      'tile-map': {
        title: 'Tile map', text: 'Scroll a level of tiles and draw only the cells on screen.',
        help: 'Left and Right to scroll', keys: arrows,
        modules: ['game.tiles']
      },
      autotile: {
        title: 'Autotile', text: 'Paint ground and let each tile pick its own edge.',
        help: 'Click to paint, right-click or Space and click to erase', keys: [],
        modules: ['game.tiles']
      },
      parallax: {
        title: 'Parallax', text: 'Move the sky, the city and the ground at different speeds.',
        help: 'Left and Right to change speed', keys: arrows,
        modules: ['game']
      },
      collisions: {
        title: 'Collisions', text: 'Stop a box against walls one axis at a time, so it can slide.',
        help: 'Left and Right to move, Space to jump', keys: [...arrows, ['Space', 'Jump', 'Jump']],
        modules: ['game', 'game.debug']
      },
      'scene-graph': {
        title: 'Scene graph', text: 'Attach moons to planets. Each child follows its parent.',
        help: 'Runs by itself', keys: [],
        modules: ['game']
      },
      cave: {
        title: 'Cave generator', text: 'Turn random noise into a cave with a seed you can repeat.',
        help: 'Space or click for a new cave', keys: [],
        modules: ['game.math']
      }
    }
  },
  {
    title: 'Motion and logic', icon: 'activity',
    samples: {
      tweens: {
        title: 'Tweens', text: 'Compare six easing curves over the same distance and time.',
        help: 'Runs by itself', keys: [],
        modules: ['game.animation']
      },
      timeline: {
        title: 'Timeline', text: 'Chain tweens, delays and callbacks into a title sequence.',
        help: 'Runs by itself, with sound', keys: [],
        modules: ['game.animation']
      },
      coroutines: {
        title: 'Coroutines', text: 'Write a timed sequence as ordinary code that pauses between ticks.',
        help: 'Runs by itself, with sound', keys: [],
        modules: ['game.tasks']
      },
      'state-machine': {
        title: 'State machine', text: 'Give a guard three moods: patrol, chase and rest.',
        help: 'Hold the mouse button or a finger to lead the guard', keys: [],
        modules: ['game.state']
      },
      scenes: {
        title: 'Scenes', text: 'Fade between scenes and put a pause screen on top.',
        help: 'Space or click to continue, P to pause', keys: [['KeyP', 'Pause', 'Pause']],
        modules: ['game.state']
      },
      signals: {
        title: 'Signals', text: 'Let one lever open doors, light a lamp and play a tone.',
        help: 'Space or click to pull the lever', keys: [],
        modules: ['game.events']
      },
      'save-data': {
        title: 'Save data', text: 'Write a small garden to a file and load it again.',
        help: 'Click to plant, S to save, C to clear, L to load', keys: [['KeyS', 'Save', 'Save'], ['KeyC', 'Clear', 'Clear'], ['KeyL', 'Load', 'Load']],
        modules: ['game.save']
      }
    }
  },
  {
    title: 'Input, UI and sound', icon: 'sliders-horizontal',
    samples: {
      'input-map': {
        title: 'Input map', text: 'Bind one action to a key, a mouse button and a gamepad.',
        help: 'Space, X, C and the arrow keys, or a gamepad', keys: [...arrows, ['Space', 'Jump', 'Jump'], ['KeyX', 'Fire', 'Fire'], ['KeyC', 'Dash', 'Dash']],
        modules: ['game.input']
      },
      drag: {
        title: 'Drag and drop', text: 'Pick up pieces, drop them, and snap them into place.',
        help: 'Drag the pieces to the empty slots', keys: [],
        modules: ['game']
      },
      tangram: {
        title: 'Tangram', text: 'Pieces of any shape that react to the pointer and snap into a square.',
        help: 'Drag the pieces into the square', keys: [],
        modules: ['game.pointing', 'game.graphics']
      },
      interface: {
        title: 'Interface', text: 'Connect a slider, a check box and a button to a drawing.',
        help: 'Use the mouse, or Tab and the arrow keys', keys: [],
        modules: ['game.ui']
      },
      form: {
        title: 'Form', text: 'Lay out a text field, tabs and a list in columns.',
        help: 'Click a field and type, or use Tab', keys: [],
        modules: ['game.ui', 'game.text']
      },
      settings: {
        title: 'Settings', text: 'A page that adapts to its width, with a text field of several lines.',
        help: 'Drag the handle on the right', keys: [],
        modules: ['game.ui', 'game.text']
      },
      components: {
        title: 'Components', text: 'A tree, a table, menus and form controls in a dark and a light theme.',
        help: 'Right click the table, drag the edge between the parts', keys: [],
        modules: ['game.ui', 'game.richtext']
      },
      inventory: {
        title: 'Inventory', text: 'Drag 500 slots around in a bag that adapts to phones and desktops.',
        help: 'Drag the items, or right click one', keys: [],
        modules: ['game.ui', 'game.sprites']
      },
      dialog: {
        title: 'Dialog', text: 'Open a modal question from a list that scrolls.',
        help: 'Click an item, or use Tab and Enter', keys: [],
        modules: ['game.ui']
      },
      sound: {
        title: 'Sound', text: 'Set the pan and pitch of a sound from a point on screen.',
        help: 'Click anywhere, with sound on', keys: [],
        modules: ['game.audio']
      },
      piano: {
        title: 'Piano', text: 'Play notes with the built-in tone generator.',
        help: 'Click the keys or press A to K', keys: [],
        modules: ['game']
      }
    }
  },
  {
    title: '3D scenes', icon: 'box',
    samples: {
      cube: {
        title: 'Cube', text: 'Start here: one mesh, one material and one camera.',
        help: 'Left and Right to spin', keys: arrows,
        modules: ['three.scene', 'three.mesh']
      },
      model: {
        title: 'glTF model', text: 'Load a .glb file and look at it from every side.',
        help: 'Drag to turn, W for wireframe', keys: [['KeyW', 'Wireframe', 'Wireframe']],
        modules: ['three.mesh', 'three.camera']
      },
      'animated-model': {
        title: 'Animated model', text: 'Play the clips of a rigged model and fade between them.',
        help: 'Drag to turn, Space to slash', keys: [['Space', 'Slash', 'Slash']],
        modules: ['three.animation', 'three.scene']
      },
      passes: {
        title: 'Render passes', text: 'See the colors, directions, depth and materials of a model as pictures.',
        help: 'Runs by itself', keys: [],
        modules: ['three.scene', 'three.effects', 'game.shader']
      },
      instances: {
        title: 'Instances', text: 'Share one mesh between 484 moving blocks.',
        help: 'Runs by itself', keys: [],
        modules: ['three.mesh', 'game.debug']
      },
      'particles-3d': {
        title: 'Campfire', text: 'Light a scene with a fire made of 3D particles.',
        help: 'Space or click for a burst', keys: [],
        modules: ['three.particles', 'three.light']
      },
      portal: {
        title: 'Portal', text: 'Thousands of sparks that the graphics card moves, and orbs with trails.',
        help: 'Drag to turn, scroll to zoom, <kbd>Space</kbd> for more', keys: [['Space', 'More', 'More sparks']],
        modules: ['three.particles', 'three.environment', 'three.camera']
      },
      'render-target': {
        title: 'Render target', text: 'Draw the world twice to put a live map in the corner.',
        help: 'Runs by itself', keys: [],
        modules: ['three.effects', 'three.camera']
      },
      picking: {
        title: 'Picking', text: 'Click blocks in a 3D scene, turn the camera and zoom.',
        help: 'Click a block, drag to turn, scroll or pinch to zoom', keys: [],
        modules: ['three.ray', 'three.lines', 'three.camera']
      },
      guides: {
        title: 'Debug guides', text: 'Draw a grid, axes and bounds over a scene.',
        help: 'Space or click for wireframe', keys: [],
        modules: ['three.debug']
      }
    }
  },
  {
    title: 'Light and materials', icon: 'sun',
    samples: {
      'moving-character': {
        title: 'Moving character', text: 'Mix standing, walking and running by speed, and attack with the arms only.',
        help: 'Drag along the bar, Space to slash', keys: [['Space', 'Slash', 'Slash']],
        modules: ['three.animation', 'three.scene']
      },
      decals: {
        title: 'Decals', text: 'Throw paint that wraps around toys and turns with them.',
        help: 'Click or tap to throw', keys: [],
        modules: ['three.decals', 'three.ray']
      },
      'lights-3d': {
        title: 'Lights in 3D', text: 'Light three PBR shapes with colored lamps, then add bloom.',
        help: 'Runs by itself', keys: [],
        modules: ['three.scene', 'three.material', 'three.light', 'three.effects']
      },
      materials: {
        title: 'PBR materials', text: 'Compare roughness and metal on eighteen spheres.',
        help: 'Hold the mouse button or a finger to look around', keys: [],
        modules: ['three.material']
      },
      shadows: {
        title: 'Shadows', text: 'Move the sun and watch the columns cast shadows.',
        help: 'Left and Right to move the sun', keys: arrows,
        modules: ['three.environment', 'three.light']
      },
      spotlights: {
        title: 'Spotlights', text: 'Sweep three colored cones across a dark stage.',
        help: 'Runs by itself', keys: [],
        modules: ['three.light']
      },
      reflections: {
        title: 'Reflections', text: 'Metal and plastic from smooth to rough, lit by a panorama.',
        help: 'Drag to turn, scroll to zoom, <kbd>Space</kbd> for reflections', keys: [['Space', 'Mirror', 'Reflections']],
        modules: ['three.environment', 'three.material', 'three.camera']
      },
      'lamp-shadows': {
        title: 'Lamp shadows', text: 'A moving lamp and a spotlight whose light stops at walls.',
        help: 'Point at an object for an outline', keys: [],
        modules: ['three.light', 'three.outline', 'three.ray']
      },
      'tone-mapping': {
        title: 'Tone mapping', text: 'Neon rings with a high dynamic range, a glow and three tone curves.',
        help: 'Click for the next curve', keys: [],
        modules: ['three.environment', 'three.material']
      },
      fog: {
        title: 'Fog', text: 'Walk through a forest as the fog clears and returns.',
        help: 'Space or click to change the fog, Left and Right to turn', keys: [...arrows, ['Space', 'Fog', 'Fog']],
        modules: ['three.environment', 'three.camera']
      },
      'post-effects': {
        title: 'Post effects', text: 'Switch between bloom, a night grade and faded film.',
        help: 'Space or click for the next look', keys: [],
        modules: ['three.effects']
      }
    }
  }
]

export const samples = Object.assign({}, ...sampleGroups.map(group => group.samples))
