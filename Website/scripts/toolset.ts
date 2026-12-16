const toolset = 'OpenWaterAgents.OpenWaterToolset'
const referenceURL = '/docs/mcp-tools/'

export function toolReference(header: string, automation: string) {
  // Use only the public tool names and access annotations. Live schemas come from Unreal.
  const declarations = [...header.matchAll(/UFUNCTION\([^\n]*\bAICallable\b[^\n]*AIAccessMode="(Read|Write)"[^\n]*\n\s*static\s+[\w<>]+\s+(\w+)\(/g)]
  const access = new Map(declarations.map(([, mode, name]) => [name, mode]))
  const table = automation.match(/^\| Tool \| Behavior \|[\s\S]*?(?=\r?\n\r?\n)/m)?.[0]
  if (!table || !access.size || access.size !== header.match(/\bAICallable\b/g)?.length) {
    throw new Error('Review Unreal tool annotations and the Docs/Automation.md table')
  }
  const tools = table.split(/\r?\n/).slice(2).map(row => {
    const entry = row.match(/^\| (\w+) \| (.+?) \|$/)
    if (!entry || !access.has(entry[1])) throw new Error('Unexpected Unreal MCP documentation row')
    const [, name, description] = entry
    const mode = access.get(name)!
    access.delete(name)
    return { name, mode, description }
  })
  if (access.size) throw new Error('Missing documentation for ' + [...access.keys()].join(', '))
  const discovery = { toolset_names: [toolset], include_schemas: true }
  const sections = ['Read', 'Write'].map(mode => {
    const entries = tools.filter(t => t.mode === mode).sort((a, b) => a.name.localeCompare(b.name, 'en'))
    return [
      `## ${mode} tools`,
      ...entries.map(t => `### ${t.name}\n\n${t.description}`),
    ].join('\n\n')
  })
  const markdown = [
    '# Unreal MCP tool reference',
    `OpenWater Agents exposes ${tools.length} tools through \`${toolset}\`. The read and write groups follow the plugin’s Unreal declarations. [Connect to the editor](/docs/agent-setup/) first.`,
    '## Discover available tools',
    'Call `list_toolsets`, then pass the following input to `describe_toolsets`. Use the schemas returned by your running editor for the exact parameters. Check both protocol errors and `structuredContent.returnValue.error`.',
    '```json\n' + JSON.stringify(discovery, null, 2) + '\n```',
    'Start with [ListWater](#listwater). Recheck actor IDs after entering or leaving Play In Editor. Get permission before using write tools in a shared level. Test changes in a disposable level.',
    '[Tool index as JSON](/mcp-tools.json) · [Copy a prompt](/prompts/) · [Example tool call](/docs/automation/#unreal-mcp)',
    ...sections,
  ].join('\n\n')
  const shortened = automation.replace(table,
    `See the [Unreal MCP tool reference](${referenceURL}) for all ${tools.length} read and write tools, or use the [JSON index](/mcp-tools.json).`)
  const index = {
    toolset_name: toolset, discovery,
    tools: tools.map(t => ({
      name: t.name, access: t.mode,
      description: t.description.replace(/\[([^\]]+)\]\([^)]+\)/g, '$1'),
      path: referenceURL + '#' + t.name.toLowerCase(),
    })),
  }
  return { markdown, shortened, index }
}
