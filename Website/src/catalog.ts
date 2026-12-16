export const brand = 'OpenLevelKit'
export const repositoryId = 'devnull9090/OpenWater'
export const repository = 'https://github.com/' + repositoryId
export const engine = 'Unreal Engine 5.9'

// The first plugin owns the home page and guides not claimed by a companion.
export const plugins = [
  {
    id: 'openwater', name: 'OpenWater', folder: 'OpenWater', path: '/',
    role: 'Runtime', status: 'Beta', shot: 'cove',
    summary: 'Real-time water simulation for Unreal Engine 5.9. Build rivers, shorelines, and waterfalls with a GPU-resident shallow water solver.',
    intro: 'Real-time, GPU-powered water simulation for Unreal Engine. Create interactive rivers, shorelines, and waterfalls.',
    compatibility: 'The desktop sample targets Windows and Unreal Engine 5.9 with a D3D12 SM6 GPU. Physical mobile and console testing is still open.',
    guideSlugs: [],
    install: '/docs/installation/', start: '/docs/quickstart/',
  },
  {
    id: 'agents', name: 'OpenWater Agents', folder: 'OpenWaterAgents', path: '/plugins/openwater-agents/',
    role: 'Editor', status: 'Experimental', shot: 'creek',
    summary: 'Control OpenWater from a coding agent through Unreal MCP. Inspect water domains, run a spill test, and read back measurements in the editor.',
    intro: 'Connect your coding agent to Unreal Editor through MCP. Inspect a river, simulate a spill, and read back measurements.',
    compatibility: 'OpenWater Agents is an experimental editor-only plugin. It requires the OpenWater runtime and Unreal’s ToolsetRegistry.',
    guideSlugs: ['agent-setup', 'mcp-tools'],
    install: '/docs/agent-setup/', start: '/docs/mcp-tools/',
  },
] as const
export type Plugin = (typeof plugins)[number]
export type PluginId = Plugin['id']
export const runtime = plugins[0]
export const agents = plugins[1]

export const links = [
  { path: '/docs/', label: 'Documentation' },
  { path: '/plugins/', label: 'Plugins' },
  { path: '/showcase/', label: 'Showcase' },
  { path: '/prompts/', label: 'AI Prompts' },
]

// One entry maps a source file to its stable public URL, navigation label and search summary.
export const groups = [
  { title: 'Getting started', guides: [
    ['installation', 'Installation', 'Installation', 'Add the free OpenWater runtime plugin to an Unreal Engine 5.9 C++ project and build your editor target on Windows.'],
    ['quickstart', 'Quickstart', 'Quickstart', 'Launch Tidepool Cove, make a wave and switch between Lumen and screen space reflections in WaterLab.'],
    ['agent-setup', 'AI agent setup', 'AgentSetup', 'Connect a trusted coding agent to the experimental OpenWater Agents toolset in Unreal Editor and run a read-only check.'],
  ] },
  { title: 'Simulation', guides: [
    ['automation', 'Water domains', 'Automation', 'Set up a water domain with Blueprint or Unreal MCP, sample terrain, configure a rectangular grid and inspect the live simulation.'],
    ['shorelines', 'Waves & shorelines', 'Shore', 'Control wave amplitude, lighting and swash at Tidepool Cove in the WaterLab beach scene.'],
    ['rivers', 'Rivers & oceans', 'Ocean', 'Connect a river to the sea with open boundaries and tidal exchange in Driftwood Inlet.'],
    ['waterfalls', 'Waterfalls & pouring', 'Falls', 'Feed a pool with a waterfall or pour a measured volume from a finite source.'],
    ['buoyancy', 'Buoyancy', 'Buoyancy', 'Set up a floating body and check immersion, force and tilt with the Survey Buoy example.'],
    ['wakes', 'Boat wakes', 'Wakes', 'Model boat wakes and spray with a moving pressure field. Compare the results with an unloaded hull.'],
    ['breakers', 'Breaking waves', 'Breakers', 'Launch airborne parcels from steep waves and check the water balance when they land.'],
    ['containers', 'Moving containers', 'Motion', 'Model acceleration and sloshing in a moving upright tank.'],
    ['outlets', 'Drains & outlets', 'Outlets', 'Drain one basin into another through a valve and measure the transfer on the CPU or GPU.'],
  ] },
  { title: 'Rendering', guides: [
    ['rendering', 'Materials & lighting', 'Rendering', 'Configure Single Layer Water, GPU-resident simulation, Lumen reflections and Nanite scenery. Review measured rendering costs.'],
    ['underwater', 'Underwater views', 'Underwater', 'Follow a camera through the moving waterline and check underwater lighting, absorption and reflections.'],
    ['caustics', 'Caustics', 'Caustics', 'Project sunlight onto a riverbed and measure the GPU cost of water caustics.'],
    ['transmission', 'Transparency', 'Transmission', 'Show translucent objects below the surface and compare separate and instanced stereo rendering.'],
    ['ray-tracing', 'Ray tracing', 'RayTracing', 'Test hardware Lumen and path-traced water at matched cameras and inspect the limitations of displaced geometry.'],
    ['portable', 'CPU & mobile preview', 'Portable', 'Use the CPU solver and compare desktop rendering with Unreal’s Windows mobile previews. Physical mobile devices are unverified.'],
    ['ripples', 'Surface artifacts', 'Ripples', 'Diagnose squares, repeated waves, shoreline seams and reflection artifacts with matched frames.'],
  ] },
  { title: 'Reference', guides: [
    ['mcp-tools', 'MCP tools', 'MCPTools', 'Search the OpenWater Agents toolset by name and check which Unreal MCP operations require write access.'],
    ['queries', 'Surface queries', 'Queries', 'Trace line segments against the water surface and query the first wet crossing on the CPU or GPU.'],
    ['checkpoints', 'Save & restore', 'Checkpoints', 'Save a water checkpoint, resume it on a different backend and verify dedicated server replay.'],
    ['numerics', 'Solver & tests', 'Numerics', 'Read the numerical methods, volume accounting rules and regression scenarios for OpenWater.'],
    ['limitations', 'Limitations', 'Limitations', 'Check which water problems fit a single height field, plus limits for gameplay, rendering and platforms.'],
    ['visual-targets', 'Visual targets', 'ReferenceReview', 'Review independent visual and performance targets for real-time water.'],
    ['release', 'Release checks', 'Release', 'Validate source, editor and Shipping archives on Windows and verify their checksums before distribution.'],
  ] },
  { title: 'Project', guides: [
    ['roadmap', 'Roadmap', 'Roadmap', 'See which features are in development and what remains to be tested.'],
    ['license', 'License & sponsorship', 'Licensing', 'OpenWater is free under MIT for personal and commercial projects. Sponsorship is optional with no revenue threshold.'],
    ['credits', 'Asset credits', 'ThirdParty', 'Find the sources and CC0 credits for the WaterLab demonstration assets.'],
  ] },
] as const

export const guides = groups.flatMap(({title, guides: entries}) => entries.map(([slug, label, file, description]) => ({
  slug, label, file, description, group: title, path: `/docs/${slug}/`,
  plugin: plugins.find(p => p.guideSlugs.some(id => id === slug)) ?? runtime,
})))
export type Guide = (typeof guides)[number]
export const guideByFile = new Map<string, Guide>(guides.map(guide => [guide.file, guide]))
export const guideAt = (path: string) => guides.find(guide => guide.path === path)
export const featuredScenes = ['cove', 'inlet', 'falls', 'creek', 'launch']
export const scenePreviews = ['inlet', 'falls', 'dive']
export const mediaURL = (name: string) => `/media/${name}`
export const markdownURL = (path: string) => path === '/' ? '/index.md' : path.replace(/\/$/, '.md')

interface Dimensions { width: number, height: number }
export interface Scene extends Dimensions {
  key: string
  title: string
  tag: string
  text: string
  image: string
  clip: string
  guide: string
}
export interface Comparison {
  title: string
  description: string
  path: string
  images: (Dimensions & { src: string, label: string })[]
}
export interface Site {
  versions: Record<PluginId, string>
  publicRepo: boolean
  scenes: Scene[]
}
export interface Heading { id: string, label: string, level: number }
export interface Page {
  path: string
  title: string
  description: string
  kind: 'plugin' | 'catalog' | 'directory' | 'guide' | 'prompts' | 'showcase' | 'comparison' | 'source' | '404'
  plugin?: PluginId
  image?: string
  headings?: Heading[]
  compare?: Comparison
}
export interface SearchEntry { title: string, group: string, path: string, text: string, label?: string }
export interface Payload { site: Site, page: Page }
