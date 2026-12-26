/*
This file is a part of stakeforge_engine: https://github.com/inanevin/stakeforge
Copyright [2025-] Inan Evin

Stakeforge is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, version 3 of the License.

Stakeforge is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Stakeforge. If not, see <https://www.gnu.org/licenses/>.

As an additional permission under section 7 of GPLv3, the copyright
holders grant the Stakeforge Game Linking Exception, version 1.0,
in GAME-LINKING-EXCEPTION.md.
*/

#include "editor/mcp/editor_mcp_widgets.hpp"
#include "editor/assets/editor_asset_io.hpp"
#include "editor/assets/editor_asset_manager.hpp"
#include "editor/commands/editor_commands_widget.hpp"
#include "editor/editor_surface_controller.hpp"
#include "editor/ui/panels/editor_panel_types.hpp"
#include "editor/ui/panels/widget_editor/editor_panel_widget_editor.hpp"

#include <sfg/core/common/hashing.hpp>
#include <sfg/core/io/file_system.hpp>
#include <sfg/core/runtime/resources/widget_def.hpp>
#include <sfg/core/vendor/nhlohmann/json.hpp>

#include <cctype>

namespace sfg
{
	namespace
	{
		string_t to_lower_copy(const string_t& input)
		{
			string_t result = input;

			for (char& ch : result)
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

			return result;
		}

		string_t normalize_rel_path(const string_t& input)
		{
			string_t result = input;
			file_system_t::fix_path(result);

			while (!result.empty() && result.front() == '/')
				result.erase(result.begin());

			while (!result.empty() && result.back() == '/')
				result.pop_back();

			return result;
		}

		void merge_json_objects(nlohmann::json& target, const nlohmann::json& patch)
		{
			if (!target.is_object() || !patch.is_object())
			{
				target = patch;
				return;
			}

			for (auto it = patch.begin(); it != patch.end(); ++it)
			{
				if (it.value().is_object() && target.contains(it.key()) && target[it.key()].is_object())
					merge_json_objects(target[it.key()], it.value());
				else
					target[it.key()] = it.value();
			}
		}

		bool parse_widget_node_type(const string_t& type_str, widget_node_type_e& out_type)
		{
			const string_t lower = to_lower_copy(type_str);

			if (lower == "container")
			{
				out_type = widget_node_type_e::container;
				return true;
			}

			if (lower == "rect")
			{
				out_type = widget_node_type_e::rect;
				return true;
			}

			if (lower == "text")
			{
				out_type = widget_node_type_e::text;
				return true;
			}

			if (lower == "image")
			{
				out_type = widget_node_type_e::image;
				return true;
			}

			if (lower == "button")
			{
				out_type = widget_node_type_e::button;
				return true;
			}

			if (lower == "checkbox")
			{
				out_type = widget_node_type_e::checkbox;
				return true;
			}

			if (lower == "slider")
			{
				out_type = widget_node_type_e::slider;
				return true;
			}

			if (lower == "progress_bar")
			{
				out_type = widget_node_type_e::progress_bar;
				return true;
			}

			if (lower == "scroll_area")
			{
				out_type = widget_node_type_e::scroll_area;
				return true;
			}

			return false;
		}

		sid_t resolve_widget_asset(const nlohmann::json& params, string_t& out_error)
		{
			const editor_asset_manager_t& manager = editor_asset_manager_t::get();
			const sid_t					  guid	  = params.value<sid_t>("guid", NULL_SID);

			if (guid != NULL_SID)
			{
				const editor_asset_t* asset = manager.find_asset(guid);

				if (asset == nullptr)
				{
					out_error = "widget asset not found for guid";
					return NULL_SID;
				}

				if (asset->descriptor != "widget"_hs)
				{
					out_error = "asset is not a widget asset";
					return NULL_SID;
				}

				return guid;
			}

			const string_t rel_path = normalize_rel_path(params.value<std::string>("path", ""));

			if (rel_path.empty())
			{
				out_error = "requires widget asset 'guid' or 'path'";
				return NULL_SID;
			}

			const string_t lower_target = to_lower_copy(rel_path);

			for (const auto& [asset_guid, asset] : manager.get_assets())
			{
				if (asset.descriptor != "widget"_hs)
					continue;

				const string_t candidate = to_lower_copy(normalize_rel_path(asset.runtime.relative_path));

				if (candidate == lower_target || candidate == lower_target + ".sfg_asset")
					return asset_guid;
			}

			out_error = "widget asset not found at path: " + rel_path;
			return NULL_SID;
		}

		bool load_widget_def(sid_t widget_guid, widget_def_t& out_def, string_t& out_error)
		{
			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(widget_guid);

			if (asset == nullptr || asset->descriptor != "widget"_hs)
			{
				out_error = "widget asset not found";
				return false;
			}

			out_def = {};

			if (!asset->runtime.has_source)
				return true;

			const nlohmann::json parsed = editor_asset_io_t::read_source(*asset);

			if (parsed.is_discarded() || !parsed.is_object())
			{
				out_error = "widget asset embedded_source is not valid JSON";
				return false;
			}

			try
			{
				parsed.get_to(out_def);
			}
			catch (const nlohmann::json::exception& error)
			{
				out_error = string_t("failed to parse widget_def_t: ") + error.what();
				return false;
			}

			return true;
		}

		editor_panel_widget_editor_t* find_matching_widget_editor_panel(sid_t widget_guid)
		{
			editor_panel_t* panel = editor_surface_controller_t::get().find_panel(EDITOR_PANEL_TYPE_WIDGET_EDITOR);

			if (panel == nullptr)
				return nullptr;

			editor_panel_widget_editor_t* widget_panel = static_cast<editor_panel_widget_editor_t*>(panel);

			if (widget_panel->get_widget_guid() != widget_guid)
				return nullptr;

			return widget_panel;
		}

		bool commit_widget_edit(sid_t widget_guid, const widget_def_t& previous, const widget_def_t& post, sid_t selected_node_guid, string_t& out_error)
		{
			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(widget_guid);

			if (asset == nullptr || asset->runtime.is_engine_asset)
			{
				out_error = "widget asset not found or read-only";
				return false;
			}

			editor_panel_widget_editor_t* panel = find_matching_widget_editor_panel(widget_guid);

			if (!editor_command_widget_edit_t::edit(panel, widget_guid, previous, post, selected_node_guid, selected_node_guid))
			{
				out_error = "failed to commit widget edit command";
				return false;
			}

			if (panel != nullptr)
				panel->apply_external_edit(post, selected_node_guid);

			return true;
		}

		sid_t resolve_node_guid(const widget_def_t& def, const nlohmann::json& params, const char* guid_key, const char* name_key, string_t& out_error)
		{
			const sid_t guid = params.value<sid_t>(guid_key, NULL_SID);

			if (guid != NULL_SID)
			{
				if (def.find_node(guid) == nullptr)
				{
					out_error = "widget node not found for guid";
					return NULL_SID;
				}

				return guid;
			}

			const string_t name = params.value<std::string>(name_key, "");

			if (!name.empty())
			{
				for (const widget_node_def_t& node : def.nodes)
				{
					if (name == node.name)
						return node.guid;
				}

				out_error = "widget node not found for name: " + name;
				return NULL_SID;
			}

			out_error = string_t("requires '") + guid_key + "' or '" + name_key + "'";
			return NULL_SID;
		}

		nlohmann::json serialize_widget_subtree(const widget_def_t& def, sid_t node_guid, u32 depth)
		{
			const widget_node_def_t* node = def.find_node(node_guid);

			if (node == nullptr || depth > 64)
				return nlohmann::json::object();

			nlohmann::json entry = *node;
			nlohmann::json kids	 = nlohmann::json::array();
			sid_t		   child = node->first_child_guid;
			u32			   guard = 0;

			while (child != NULL_SID && guard < 1024)
			{
				const widget_node_def_t* child_node = def.find_node(child);

				if (child_node == nullptr)
					break;

				kids.push_back(serialize_widget_subtree(def, child, depth + 1));
				child = child_node->next_sibling_guid;
				++guard;
			}

			entry["children"] = kids;
			return entry;
		}

		nlohmann::json serialize_widget_roots(const widget_def_t& def)
		{
			nlohmann::json roots = nlohmann::json::array();

			for (const widget_node_def_t& node : def.nodes)
			{
				if (node.parent_guid == NULL_SID)
					roots.push_back(serialize_widget_subtree(def, node.guid, 0));
			}

			return roots;
		}

		bool apply_node_patch(widget_def_t& def, sid_t node_guid, const nlohmann::json& spec, bool is_create, string_t& out_error)
		{
			widget_node_def_t* node = def.find_node(node_guid);

			if (node == nullptr)
			{
				out_error = "widget node not found";
				return false;
			}

			// preserve intrusive tree pointers across JSON deserialization
			const sid_t saved_guid		   = node->guid;
			const sid_t saved_parent	   = node->parent_guid;
			const sid_t saved_first_child  = node->first_child_guid;
			const sid_t saved_next_sibling = node->next_sibling_guid;

			nlohmann::json node_json = *node;

			if (spec.contains("new_name") && spec["new_name"].is_string())
				node_json["name"] = spec["new_name"].get<std::string>();
			else if (is_create && spec.contains("name") && spec["name"].is_string())
				node_json["name"] = spec["name"].get<std::string>();

			if (spec.contains("draw_order_offset") && spec["draw_order_offset"].is_number_integer())
				node_json["draw_order_offset"] = spec["draw_order_offset"].get<i32>();

			if (spec.contains("layout") && spec["layout"].is_object())
			{
				if (!node_json.contains("layout") || !node_json["layout"].is_object())
					node_json["layout"] = nlohmann::json::object();

				merge_json_objects(node_json["layout"], spec["layout"]);
			}

			if (spec.contains("paint") && spec["paint"].is_object())
			{
				if (!node_json.contains("paint") || !node_json["paint"].is_object())
					node_json["paint"] = nlohmann::json::object();

				merge_json_objects(node_json["paint"], spec["paint"]);
			}

			if (spec.contains("render") && spec["render"].is_object())
			{
				if (!node_json.contains("render") || !node_json["render"].is_object())
					node_json["render"] = nlohmann::json::object();

				merge_json_objects(node_json["render"], spec["render"]);
			}

			widget_node_def_t updated = {};

			try
			{
				node_json.get_to(updated);
			}
			catch (const nlohmann::json::exception& error)
			{
				out_error = string_t("failed to apply widget node properties: ") + error.what();
				return false;
			}

			updated.guid			  = saved_guid;
			updated.parent_guid		  = saved_parent;
			updated.first_child_guid  = saved_first_child;
			updated.next_sibling_guid = saved_next_sibling;
			*node					  = updated;

			// convenience: allow setting 'text' directly on a text node or composite control (e.g. button/checkbox label child)
			if (spec.contains("text") && spec["text"].is_string())
			{
				const string_t text_value = spec["text"].get<std::string>();

				if (node->paint_kind == ui::paint_kind_e::text)
					node->text = text_value;
				else
				{
					sid_t child = node->first_child_guid;
					u32	  guard = 0;

					while (child != NULL_SID && guard < 128)
					{
						widget_node_def_t* child_node = def.find_node(child);

						if (child_node == nullptr)
							break;

						if (child_node->paint_kind == ui::paint_kind_e::text)
						{
							child_node->text = text_value;
							break;
						}

						child = child_node->next_sibling_guid;
						++guard;
					}
				}
			}

			return true;
		}

		sid_t add_node_recursive(widget_def_t& def, sid_t parent_guid, const nlohmann::json& spec, u32 depth, string_t& out_error)
		{
			if (depth > 32)
			{
				out_error = "widget hierarchy nesting depth limit exceeded";
				return NULL_SID;
			}

			const string_t	   type_str = spec.value<std::string>("type", "container");
			widget_node_type_e type		= widget_node_type_e::container;

			if (!parse_widget_node_type(type_str, type))
			{
				out_error = "invalid widget node type '" + type_str + "' (expected: container, rect, text, image, button, checkbox, slider, progress_bar, scroll_area)";
				return NULL_SID;
			}

			const sid_t created_guid = def.add_template_node(type, parent_guid);

			if (created_guid == NULL_SID)
			{
				out_error = "failed to create widget template node";
				return NULL_SID;
			}

			if (!apply_node_patch(def, created_guid, spec, true, out_error))
				return NULL_SID;

			if (spec.contains("children") && spec["children"].is_array())
			{
				for (const nlohmann::json& child_spec : spec["children"])
				{
					if (!child_spec.is_object())
					{
						out_error = "each entry in 'children' must be a JSON object";
						return NULL_SID;
					}

					if (add_node_recursive(def, created_guid, child_spec, depth + 1, out_error) == NULL_SID)
						return NULL_SID;
				}
			}

			return created_guid;
		}

		bool handle_widget_get(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t widget_guid = resolve_widget_asset(params, out_error);

			if (widget_guid == NULL_SID)
				return false;

			widget_def_t def = {};

			if (!load_widget_def(widget_guid, def, out_error))
				return false;

			const editor_asset_t* asset = editor_asset_manager_t::get().find_asset(widget_guid);

			out_result					= nlohmann::json::object();
			out_result["guid"]			= widget_guid;
			out_result["relative_path"] = asset != nullptr ? asset->runtime.relative_path : "";
			out_result["root_guid"]		= def.get_first_root_guid();
			out_result["node_count"]	= def.nodes.size();
			out_result["tree"]			= serialize_widget_roots(def);
			return true;
		}

		bool handle_widget_add_node(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t widget_guid = resolve_widget_asset(params, out_error);

			if (widget_guid == NULL_SID)
				return false;

			widget_def_t previous = {};

			if (!load_widget_def(widget_guid, previous, out_error))
				return false;

			widget_def_t post		  = previous;
			const bool	 replace_root = params.value<bool>("replace_root", false);
			sid_t		 parent_guid  = NULL_SID;

			if (replace_root)
				post.nodes.resize(0);
			else if (params.contains("parent_guid"))
			{
				const sid_t requested = params["parent_guid"].get<sid_t>();

				if (requested != 0 && requested != NULL_SID)
				{
					if (post.find_node(requested) == nullptr)
					{
						out_error = "parent_guid not found in widget";
						return false;
					}

					parent_guid = requested;
				}
			}
			else if (params.contains("parent_name") && params["parent_name"].is_string() && !params["parent_name"].get<std::string>().empty())
			{
				parent_guid = resolve_node_guid(post, params, "parent_guid", "parent_name", out_error);

				if (parent_guid == NULL_SID)
					return false;
			}
			else
				parent_guid = post.get_first_root_guid();

			const sid_t created_guid = add_node_recursive(post, parent_guid, params, 0, out_error);

			if (created_guid == NULL_SID)
				return false;

			if (!commit_widget_edit(widget_guid, previous, post, created_guid, out_error))
				return false;

			out_result				 = nlohmann::json::object();
			out_result["guid"]		 = widget_guid;
			out_result["node_guid"]	 = created_guid;
			out_result["node_count"] = post.nodes.size();
			out_result["node"]		 = serialize_widget_subtree(post, created_guid, 0);
			return true;
		}

		bool handle_widget_set_node(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t widget_guid = resolve_widget_asset(params, out_error);

			if (widget_guid == NULL_SID)
				return false;

			widget_def_t previous = {};

			if (!load_widget_def(widget_guid, previous, out_error))
				return false;

			widget_def_t post	   = previous;
			const sid_t	 node_guid = resolve_node_guid(post, params, "node_guid", "node_name", out_error);

			if (node_guid == NULL_SID)
				return false;

			if (!apply_node_patch(post, node_guid, params, false, out_error))
				return false;

			if (!commit_widget_edit(widget_guid, previous, post, node_guid, out_error))
				return false;

			out_result				= nlohmann::json::object();
			out_result["guid"]		= widget_guid;
			out_result["node_guid"] = node_guid;
			out_result["node"]		= serialize_widget_subtree(post, node_guid, 0);
			return true;
		}

		bool handle_widget_reparent_node(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t widget_guid = resolve_widget_asset(params, out_error);

			if (widget_guid == NULL_SID)
				return false;

			widget_def_t previous = {};

			if (!load_widget_def(widget_guid, previous, out_error))
				return false;

			widget_def_t post	   = previous;
			const sid_t	 node_guid = resolve_node_guid(post, params, "node_guid", "node_name", out_error);

			if (node_guid == NULL_SID)
				return false;

			if (params.contains("parent_guid") || params.contains("parent_name"))
			{
				sid_t new_parent = NULL_SID;

				if (params.contains("parent_guid"))
				{
					const sid_t req = params["parent_guid"].get<sid_t>();

					if (req != 0 && req != NULL_SID)
					{
						if (post.find_node(req) == nullptr)
						{
							out_error = "parent_guid not found in widget";
							return false;
						}

						new_parent = req;
					}
				}
				else if (params.contains("parent_name") && params["parent_name"].is_string() && !params["parent_name"].get<std::string>().empty())
				{
					new_parent = resolve_node_guid(post, params, "parent_guid", "parent_name", out_error);

					if (new_parent == NULL_SID)
						return false;
				}

				if (new_parent == node_guid || (new_parent != NULL_SID && post.is_descendant_of(new_parent, node_guid)))
				{
					out_error = "cannot reparent a widget node under itself or its own descendant";
					return false;
				}

				post.attach_node(node_guid, new_parent);
			}

			if (params.contains("move_delta") && params["move_delta"].is_number_integer())
				post.move_sibling(node_guid, params["move_delta"].get<i32>());

			if (!commit_widget_edit(widget_guid, previous, post, node_guid, out_error))
				return false;

			out_result				= nlohmann::json::object();
			out_result["guid"]		= widget_guid;
			out_result["node_guid"] = node_guid;
			out_result["node"]		= serialize_widget_subtree(post, node_guid, 0);
			return true;
		}

		bool handle_widget_delete_node(const nlohmann::json& params, nlohmann::json& out_result, string_t& out_error)
		{
			const sid_t widget_guid = resolve_widget_asset(params, out_error);

			if (widget_guid == NULL_SID)
				return false;

			widget_def_t previous = {};

			if (!load_widget_def(widget_guid, previous, out_error))
				return false;

			widget_def_t post	   = previous;
			const sid_t	 node_guid = resolve_node_guid(post, params, "node_guid", "node_name", out_error);

			if (node_guid == NULL_SID)
				return false;

			const size_t before_count = post.nodes.size();

			if (!post.delete_subtree(node_guid))
			{
				out_error = "failed to delete widget node subtree";
				return false;
			}

			if (!commit_widget_edit(widget_guid, previous, post, post.get_first_root_guid(), out_error))
				return false;

			out_result					= nlohmann::json::object();
			out_result["guid"]			= widget_guid;
			out_result["deleted_nodes"] = before_count - post.nodes.size();
			out_result["node_count"]	= post.nodes.size();
			return true;
		}
	}

	bool editor_mcp_dispatch_widget_method(const string_t& method, const nlohmann::json& params, bool& out_ok, nlohmann::json& out_result, string_t& out_error)
	{
		if (method == "widget_get")
		{
			out_ok = handle_widget_get(params, out_result, out_error);
			return true;
		}

		if (method == "widget_add_node")
		{
			out_ok = handle_widget_add_node(params, out_result, out_error);
			return true;
		}

		if (method == "widget_set_node")
		{
			out_ok = handle_widget_set_node(params, out_result, out_error);
			return true;
		}

		if (method == "widget_reparent_node")
		{
			out_ok = handle_widget_reparent_node(params, out_result, out_error);
			return true;
		}

		if (method == "widget_delete_node")
		{
			out_ok = handle_widget_delete_node(params, out_result, out_error);
			return true;
		}

		return false;
	}
}
