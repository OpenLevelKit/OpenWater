import type { PluginId } from './catalog.ts'

export interface Prompt {
  id: string
  label: string
  title: string
  requires: string
  plugin: PluginId
  guide: string
  text: string
}

const editor = 'In my selected Unreal Editor, discover OpenWaterAgents.OpenWaterToolset with list_toolsets and describe_toolsets (include_schemas=true). Check tool errors and structuredContent.returnValue.error. '
const session = 'OpenWater Agents and a trusted Unreal MCP connection in a disposable level'

export const prompts: Prompt[] = [
  {
    id: 'install', label: 'Install plugin', title: 'Install OpenWater', plugin: 'openwater',
    guide: '/docs/installation/', requires: 'OpenWater source and a UE 5.9 C++ project',
    text: 'Set up OpenWater in my Unreal Engine 5.9 C++ project. Copy Plugins/OpenWater from the OpenWater checkout, skipping Binaries and Intermediate. Enable the plugin, build the editor target, and report the result. Ask before replacing files or if either project path is unclear.',
  },
  {
    id: 'river', label: 'Create a river', title: 'Create a river domain', plugin: 'agents',
    guide: '/docs/automation/#fit-a-grid-to-a-river', requires: session,
    text: editor + 'Call ListWater, then CreateWater for a new paused river with width 96 and rows 24. InspectWater at u=0.5, v=0.5 on the new ID. Report grid size, spacing and depth. Leave existing actors alone and do not save the level.',
  },
  {
    id: 'shore', label: 'Run a demo', title: 'Launch Tidepool Cove', plugin: 'openwater',
    guide: '/docs/quickstart/', requires: 'WaterLab on Windows with UE 5.9 and a D3D12 SM6 GPU',
    text: 'From the OpenWater checkout, check the UE 5.9 Windows prerequisites and confirm WaterLab is closed. Run ./Tools/creek.ps1 Play -Scene Shore. Tell me how to make a wave, change the time of day, and compare Lumen reflections. Leave the project files unchanged.',
  },
  {
    id: 'connect', label: 'Connect MCP', title: 'Check the Unreal MCP connection', plugin: 'agents',
    guide: '/docs/agent-setup/', requires: 'OpenWater Agents in your selected editor',
    text: editor + 'Confirm ListWater is available, run it once and summarize the returned domain IDs, presets, dimensions and running states. If the toolset is missing, explain which editor plugins to check. Keep this inspection read-only.',
  },
  {
    id: 'spill', label: 'Test a spill', title: 'Measure a broken sink', plugin: 'agents',
    guide: '/docs/mcp-tools/#controlwater', requires: session,
    text: editor + 'Use CreateWater to make a new paused sink of width 64. Only on that ID, call ControlWater with break and then step for 0.25 seconds. InspectWater at u=0.64, v=0.5. Report actual simulated time, positive depth or a dry cell, and volume error. Do not save or edit any existing domain.',
  },
  {
    id: 'probes', label: 'Probe water', title: 'Sample an existing water surface', plugin: 'agents',
    guide: '/docs/mcp-tools/#probewater', requires: 'A running OpenWater domain and Unreal MCP',
    text: editor + 'Use ListWater to choose my running domain. Ask if there is more than one. Request one ProbeWater sample at the center. Poll the returned ticket until ready, with a 5-second timeout. Report the sample time, depth and velocity with units. Do not change the domain or force a GPU sync.',
  },
  {
    id: 'lighting', label: 'Compare lighting', title: 'Compare Lumen and Nanite in the creek', plugin: 'openwater',
    guide: '/docs/rendering/', requires: 'WaterLab on Windows with a D3D12 SM6 GPU',
    text: 'In my OpenWater checkout, check that WaterLab is closed and run ./Tools/creek.ps1 Compare -Scene Creek. Inspect the matched captures in build/Creek/compare.html. Explain how Lumen affects water reflections and how Nanite affects surrounding rocks and foliage. Separate observations from guesses. Keep captures local.',
  },
  {
    id: 'solver', label: 'Test the solver', title: 'Run the portable water tests', plugin: 'openwater',
    guide: '/docs/numerics/', requires: 'OpenWater checkout and MSVC x64 build tools on Windows',
    text: 'Read AGENTS.md and Docs/Numerics.md in the OpenWater checkout. Run ./Tools/test.ps1 to test the CPU reference without Unreal Editor. Report the scenarios tested, any failures, and the volume errors the tests actually print. Stop on failure and propose a minimal reproduction before changing code.',
  },
]
export const featuredPrompts: Record<PluginId, string[]> = {
  openwater: ['install', 'river', 'shore', 'spill'],
  agents: ['connect', 'river', 'spill', 'probes'],
}
