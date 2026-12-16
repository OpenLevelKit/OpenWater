# Set up an AI agent

OpenWater Agents connects a trusted coding agent to OpenWater through Unreal Engine 5.9's experimental Model Context Protocol (MCP) tools. It runs in the editor. You can still use the runtime without an agent.

## Enable editor support

The WaterLab checkout already enables the editor companion. For another C++ project, [install the runtime](/docs/installation/) first. Copy `Plugins/OpenWaterAgents` from the full source checkout alongside it, omitting generated binaries and intermediate files.

Add this entry to the project's existing `Plugins` array. Preserve the other plugins, regenerate your project files as needed and build the editor target.

```json
{ "Name": "OpenWaterAgents", "Enabled": true, "TargetAllowList": ["Editor"] }
```

## Connect to the right editor

Open a disposable test level. Enable the native Unreal MCP server for your editor and check **Output Log** for its actual local endpoint. Use that URL with a trusted MCP client. The tested local setup used `http://127.0.0.1:8000/mcp`. The port can differ across sessions.

Keep the server on a trusted local connection. Editor tools can write to the project. Check the selected project before granting access or applying a change.

## Discover the toolset

Ask your agent to call `list_toolsets`, then pass this input to `describe_toolsets` in search mode.

```json
{
  "toolset_names": ["OpenWaterAgents.OpenWaterToolset"],
  "include_schemas": true
}
```

Use the live schemas. If discovery fails, check the plugin's editor-only target, the native ToolsetRegistry dependency, the project and the server address.

## Verify read-only access

Send this request through `call_tool` in search mode. An empty domain list is a valid response in a fresh level.

```json
{
  "toolset_name": "OpenWaterAgents.OpenWaterToolset",
  "tool_name": "ListWater",
  "arguments": {}
}
```

Check protocol errors and `structuredContent.returnValue.error`. Play In Editor takes priority while active. Refresh domain IDs whenever you enter or leave play.

## Run a controlled experiment

Choose the [broken sink prompt](/prompts/#spill) in a disposable level. It creates a paused domain, breaks a wall, advances the simulation by a quarter second and samples the floor. Check for positive depth and near-zero volume error. Keep the test level unsaved.

Read [Unreal MCP tools](/docs/mcp-tools/) for the full command list and access modes. Agents can also use [the Markdown guide index](/llms.txt) or [the full documentation](/llms-full.txt).
