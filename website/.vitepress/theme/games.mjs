const arrows = [['ArrowLeft', '←', 'Left'], ['ArrowRight', '→', 'Right']]
const orbit = [...arrows, ['ArrowUp', '↑', 'Up'], ['ArrowDown', '↓', 'Down']]
const tree = 'https://github.com/Fanorisky/CastrelEngine/tree/main/examples/'

// `keys` become on-screen buttons on touch devices.
export const games = {
  cloudstep: {
    title: 'Cloudstep Observatory', kind: '3D scene', ratio: '880 / 520',
    text: 'A glTF scene of 153 nodes with PBR materials, shadows, particles and bloom.',
    alt: 'A floating observatory with glowing crystals under a dusk sky',
    help: 'Drag to look around, scroll to zoom, F for bloom and color grading',
    keys: [...arrows, ['KeyF', 'Effects', 'Effects']],
    run: 'rook run examples/gltf-gallery --renderer gl', source: tree + 'gltf-gallery'
  },
  moonkeep: {
    title: 'Moonkeep', kind: 'Platformer', ratio: '16 / 9',
    text: 'Jump across the rooftops, collect nine shards and reach the gate.',
    alt: 'A small knight running past a moonlit castle',
    help: 'Enter to start, arrow keys and Space, or the on-screen stick and button',
    keys: [],
    run: 'rook run examples/moonkeep', source: tree + 'moonkeep'
  },
  relay: {
    title: 'Neon Relay', kind: 'Rhythm game', ratio: '16 / 9',
    text: 'Switch lanes on the beat to take the gold cells and dodge the red gates.',
    alt: 'A ship flying down a neon road toward a setting sun',
    help: 'Space to start, Left and Right to change lanes',
    keys: [...arrows, ['Space', 'Start', 'Start']],
    run: 'rook run examples/relay', source: tree + 'relay', guide: '/reference/relay.html'
  },
  citadel: {
    title: 'Citadel', kind: '3D in one file', ratio: '16 / 9',
    text: 'A castle built from blocks in code, with an orbit camera and no asset files.',
    alt: 'A blocky 3D castle on a floating island',
    help: 'Arrow keys to orbit, Space to stop the spin',
    keys: orbit,
    run: 'rook run examples/citadel.rook', source: tree.replace('tree', 'blob') + 'citadel.rook'
  },
  workshop: {
    title: 'Castrel Workshop', kind: 'UI tools', ratio: '880 / 520',
    text: 'A particle editor with text fields, tabs, sliders and gamepad focus.',
    alt: 'A particle editor with sliders beside a glowing burst',
    help: 'Use the mouse, or Tab and the arrow keys',
    keys: [],
    run: 'rook run examples/workshop', source: tree + 'workshop'
  }
}

export const samples = {
  sprites: {
    title: 'Sprites', text: 'Animate a sprite sheet and move it with an input map.',
    help: 'Left and Right to run, Space to jump', keys: [...arrows, ['Space', 'Jump', 'Jump']],
    modules: ['game', 'game.input']
  },
  particles: {
    title: 'Particles', text: 'Emit sparks that change color and size over their lifetime.',
    help: 'Hold the mouse button or a finger to move the emitter', keys: [],
    modules: ['game.particles', 'game.graphics']
  },
  tweens: {
    title: 'Tweens', text: 'Compare six easing curves over the same distance and time.',
    help: 'Runs by itself', keys: [], modules: ['game.animation']
  },
  'scene-graph': {
    title: 'Scene graph', text: 'Attach moons to planets. Each child follows its parent.',
    help: 'Runs by itself', keys: [], modules: ['game']
  },
  camera: {
    title: 'Camera', text: 'Follow a ship smoothly, zoom in, and shake the view.',
    help: 'Left and Right to steer, Up to zoom, Space to shake',
    keys: [...arrows, ['ArrowUp', 'Zoom', 'Zoom'], ['Space', 'Shake', 'Shake']], modules: ['game.camera', 'game.math']
  },
  interface: {
    title: 'Interface', text: 'Connect a slider, a check box and a button to a drawing.',
    help: 'Use the mouse, or Tab and the arrow keys', keys: [], modules: ['game.ui']
  },
  coroutines: {
    title: 'Coroutines', text: 'Write a timed sequence as ordinary code that pauses between ticks.',
    help: 'Runs by itself, with sound', keys: [], modules: ['game.tasks']
  },
  'lights-3d': {
    title: 'Lights in 3D', text: 'Light three PBR shapes with colored lamps, then add bloom.',
    help: 'Runs by itself', keys: [], modules: ['three.scene', 'three.material', 'three.light', 'three.effects']
  }
}
