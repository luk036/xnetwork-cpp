#pragma once

/**
 * @file hadlock.hpp
 * Hadlock's algorithm: planar MAX-CUT -> minimum weight perfect matching on dual.
 *
 * The algorithm is accelerated by **biconnected component decomposition**:
 * MAX-CUT is additive over biconnected components because edges in different
 * blocks share only articulation points and cannot form cycles together.
 * Processing each block independently dramatically reduces the size of the
 * dual-graph shortest-path and MWPM subproblems.
 *
 * Reference:
 *   Hadlock, F. O. (1975). "Finding a Maximum Cut of a Planar Graph in
 *   Polynomial Time." SIAM Journal on Computing, 4(3), 221-225.
 */

#include <algorithm>
#include <cassert>
#include <functional>
#include <limits>
#include <map>
#include <py2cpp/dict.hpp>
#include <py2cpp/set.hpp>
#include <queue>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>
#include <xnetwork/detail/blossom.hpp>
#include <xnetwork/exception.hpp>
#include <xnetwork/thread_pool.hpp>

// Hash for std::pair - needed by py::set<std::pair<...>> (backed by unordered_set)
namespace std {
    template <typename T1, typename T2> struct hash<pair<T1, T2>> {
        size_t operator()(const pair<T1, T2>& p) const {
            return hash<T1>{}(p.first) ^ (hash<T2>{}(p.second) << 1);
        }
    };
}  // namespace std

namespace detail {

    constexpr int INF = std::numeric_limits<int>::max() / 2;

    template <typename Node> struct DualEdge {
        int neighbor;
        int weight;
        std::pair<Node, Node> primal;
    };

    // -------------------------------------------------------------------
    // Dual graph construction
    //
    // Each face -> dual vertex. Two dual vertices connect if faces share a
    // primal edge. Parallel edges -> only the minimum-weight edge is kept.
    // -------------------------------------------------------------------
    /**
     * @brief Build the planar dual graph: faces become vertices, shared primal
     *        edges become edges with equal weight.
     *
     * @dot
     *   digraph dual_construction {
     *     bgcolor="transparent"; splines=true;
     *     subgraph cluster_primal {
     *       label="Primal"; style=solid; color="#27ae60";
     *       node [shape=circle, style=filled, fillcolor="#d5f5e3"];
     *       pa; pb; pc; pd;
     *       pa -> pb -> pc -> pd -> pa;
     *     }
     *     subgraph cluster_dual {
     *       label="Dual"; style=solid; color="#e74c3c";
     *       node [shape=box, style=filled, fillcolor="#fadbd8"];
     *       da [label="Face A"]; db [label="Face B"];
     *       da -> db [label="shared edge"];
     *     }
     *     pa -> da [style=dashed, color="#888", label="maps to"];
     *   }
     * @enddot
     *
     * @tparam Node        node type
     * @tparam WeightFunc  callable ``int(Node, Node)``
     * @param faces        face boundaries (cyclic node sequences)
     * @param weight       edge-weight function
     * @return vector of adjacency lists for the dual graph
     */
    template <typename Node, typename WeightFunc>
    auto build_dual(const std::vector<std::vector<Node>>& faces,
                    WeightFunc weight) -> std::vector<std::vector<DualEdge<Node>>> {
        const auto n_face = faces.size();

        std::unordered_map<std::pair<Node, Node>, std::vector<int>> edge_face_map;
        edge_face_map.reserve(n_face * 2);
        for (size_t fi = 0; fi < n_face; ++fi) {
            const auto& f = faces[fi];
            const auto sz = f.size();
            for (size_t i = 0; i < sz; ++i) {
                auto u = f[i];
                auto v = f[(i + 1) % sz];
                if (u > v) std::swap(u, v);
                edge_face_map[{u, v}].push_back(static_cast<int>(fi));
            }
        }

        std::unordered_map<std::pair<int, int>, std::pair<int, std::pair<Node, Node>>> best;
        best.reserve(edge_face_map.size());
        for (const auto& [primal_key, face_ids] : edge_face_map) {
            if (face_ids.size() < 2) continue;
            const auto& [u, v] = primal_key;
            const int w = weight(u, v);
            for (size_t a = 0; a < face_ids.size(); ++a) {
                for (size_t b = a + 1; b < face_ids.size(); ++b) {
                    int fi = face_ids[a];
                    int fj = face_ids[b];
                    if (fi == fj) continue;  // bridge: both traversals hit the same face
                    if (fi > fj) std::swap(fi, fj);
                    auto it = best.find({fi, fj});
                    if (it == best.end() || w < it->second.first) {
                        best[{fi, fj}] = {w, {u, v}};
                    }
                }
            }
        }

        std::vector<std::vector<DualEdge<Node>>> dual(n_face);
        auto* dual_raw = dual.data();
        for (const auto& [key, info] : best) {
            const auto& [fi, fj] = key;
            const auto& [w, primal] = info;
            dual_raw[fi].push_back({fj, w, primal});
            dual_raw[fj].push_back({fi, w, primal});
        }
        return dual;
    }

    // -------------------------------------------------------------------
    // Dijkstra shortest path
    // -------------------------------------------------------------------
    template <typename Node>
    auto dijkstra(const std::vector<std::vector<DualEdge<Node>>>& dual,
                  int src) -> std::pair<std::vector<int>, std::vector<int>>;

    inline auto reconstruct_path(const std::vector<int>& prev, int src,
                                 int dst) -> std::vector<int> {
        if (src == dst) return std::vector<int>{src};
        if (dst < 0 || static_cast<size_t>(dst) >= prev.size() ||
            prev[static_cast<size_t>(dst)] == -1) {
            return {};
        }
        std::vector<int> path;
        int v = dst;
        while (v != -1 && v != src) {
            path.push_back(v);
            v = prev[static_cast<size_t>(v)];
        }
        if (v != src) return {};
        path.push_back(src);
        std::reverse(path.begin(), path.end());
        return path;
    }

    // -------------------------------------------------------------------
    // Minimum Weight Perfect Matching
    // -------------------------------------------------------------------

    /**
     * @brief Minimum-weight perfect matching via Edmonds' blossom algorithm.
     *
     * `dist` is the all-pairs distance matrix indexed by face id; only the
     * entries for `odd_faces` are used. This replaces the exact/greedy dispatch
     * (whose DP reconstruction was wrong) so MAX-CUT keeps its guarantee for
     * large odd-face sets.
     */
    template <typename Node> auto min_weight_perfect_matching(
        const std::vector<int>& odd_faces,
        const std::vector<std::vector<int>>& dist) -> std::vector<std::pair<int, int>> {
        auto weight = [&dist](int a, int b) -> double {
            return static_cast<double>(dist[static_cast<size_t>(a)][static_cast<size_t>(b)]);
        };
        return blossom_min_weight_perfect_matching(odd_faces, weight);
    }

    // -------------------------------------------------------------------
    // Biconnected Component Decomposition (for MAX-CUT speedup)
    // -------------------------------------------------------------------

    /**
     * @brief Decompose a graph into its biconnected components (blocks).
     *
     * MAX-CUT is additive over biconnected components because edges in
     * different blocks share only articulation points and cannot form
     * cycles together.  Processing each block independently reduces the
     * size of the dual-graph shortest-path and MWPM subproblems.
     *
     * Uses a DFS-based algorithm (Tarjan) tracking discovery time and
     * low-link values, pushing/poping edges onto a stack.
     *
     * @tparam Graph  Graph type (must provide `node_t`, `operator[]`, begin/end)
     * @param G       The input graph.
     * @return        Vector of node-sets, one per biconnected component.
     *                Articulation points may appear in multiple components;
     *                each edge belongs to exactly one component.
     */
    template <typename Graph>
    auto biconnected_components(const Graph& G) -> std::vector<py::set<typename Graph::node_t>>;

    // -------------------------------------------------------------------
    // Core Hadlock solver (single component)
    // -------------------------------------------------------------------

    /**
     * @brief Solve MAX-CUT for a single planar biconnected component.
     *
     * This is the core Hadlock logic factored out so it can be called once
     * per biconnected component.  The existing 3-argument overload of
     * `solve_hadlock_max_cut` delegates here.
     *
     * @dot
     *   digraph hadlock_component_flow {
     *     rankdir=TB; bgcolor="transparent";
     *     node [shape=box, style=filled, fillcolor="#d4e6f1"];
     *     step1 [label="1. Build dual graph\nfaces -> vertices", fillcolor="#a9cce3"];
     *     step2 [label="2. Find odd-degree\nfaces"];
     *     step3 [label="3. All-pairs shortest\npaths on dual"];
     *     step4 [label="4. Min-weight perfect\nmatching (MWPM)"];
     *     step5 [label="5. Walk matched paths\ncollect primal edges"];
     *     step6 [label="6. Max cut = all edges\nnot excluded", fillcolor="#7fb3d8"];
     *     step1 -> step2 -> step3;
     *     step3 -> step4 -> step5 -> step6;
     *   }
     * @enddot
     *
     * @tparam Graph      Graph type
     * @tparam WeightFunc Callable `(u, v) -> int`
     * @param G           Planar graph (or subgraph)
     * @param weight      Edge weight function
     * @param faces       Face boundaries (cyclic node sequences)
     * @return            Set of edges in the maximum cut
     */
    template <typename Graph, typename WeightFunc>
    auto solve_hadlock_component(const Graph& G, WeightFunc weight,
                                 const std::vector<std::vector<typename Graph::node_t>>& faces)
        -> py::set<std::pair<typename Graph::node_t, typename Graph::node_t>> {
        using node_t = typename Graph::node_t;

        // (1) Build the dual graph
        const auto dual = build_dual<node_t>(faces, weight);

        // (2) Identify odd-degree faces
        std::vector<int> odd_faces;
        for (size_t i = 0; i < faces.size(); ++i) {
            if (faces[i].size() % 2 == 1) {
                odd_faces.push_back(static_cast<int>(i));
            }
        }

        // No odd faces -> graph is bipartite -> all edges are in the cut
        if (odd_faces.size() < 2) {
            py::set<std::pair<node_t, node_t>> all_edges;
            for (const auto& e : G.edges()) {
                all_edges.insert(e);
            }
            return all_edges;
        }

        // Handshaking on the face list (sum of face lengths = 2|E|) guarantees an
        // even number of odd faces. An odd count means the supplied face set is
        // malformed; dropping a terminal here would silently return a suboptimal cut.
        if (odd_faces.size() % 2 != 0) {
            throw xnetwork::XNetworkAlgorithmError(
                "hadlock: odd number of odd-degree faces; the face list is malformed");
        }

        const auto n_odd = odd_faces.size();
        const auto n_face = faces.size();

        std::vector<char> is_odd(n_face, 0);
        for (const auto f : odd_faces) is_odd[static_cast<size_t>(f)] = 1;

        // (3) Shortest paths from every odd face, keyed by face id (the matching
        //     weight function indexes rows by face id, not by odd-face position).
        //     Only predecessors are retained; matched-pair paths are reconstructed
        //     on demand in step (5), avoiding the O(n_odd^2) all-pairs path table.
        std::vector<std::vector<int>> dist_mat(n_face);
        std::vector<std::vector<int>> prev_mat(n_face);

        for (size_t i = 0; i < n_odd; ++i) {
            auto [dist, prev] = dijkstra<node_t>(dual, odd_faces[i]);
            const auto face = static_cast<size_t>(odd_faces[i]);
            dist_mat[face] = std::move(dist);
            prev_mat[face] = std::move(prev);
        }

        // (4) Minimum weight perfect matching on odd-face distances
        auto matching = min_weight_perfect_matching<node_t>(odd_faces, dist_mat);

        // (5) Collect primal edges excluded from the cut
        // Build dual-edge -> primal-edge lookup
        std::unordered_map<std::pair<int, int>, std::pair<node_t, node_t>> dedge_primal;
        dedge_primal.reserve(dual.size() * 3);
        for (size_t fi = 0; fi < dual.size(); ++fi) {
            for (const auto& e : dual[fi]) {
                int a = static_cast<int>(fi);
                int b = e.neighbor;
                if (a > b) std::swap(a, b);
                dedge_primal[{a, b}] = e.primal;
            }
        }

        // Walk each matched-pair path in the dual to find primal edges to exclude
        std::set<std::pair<node_t, node_t>> excluded;
        for (const auto& [u_face, v_face] : matching) {
            if (!is_odd[static_cast<size_t>(u_face)] ||
                !is_odd[static_cast<size_t>(v_face)]) {
                continue;
            }

            const auto path =
                reconstruct_path(prev_mat[static_cast<size_t>(u_face)], u_face, v_face);
            for (size_t k = 0; k + 1 < path.size(); ++k) {
                int a = path[k];
                int b = path[k + 1];
                if (a > b) std::swap(a, b);
                auto it = dedge_primal.find({a, b});
                if (it != dedge_primal.end()) {
                    auto [pu, pv] = it->second;
                    if (pu > pv) std::swap(pu, pv);
                    excluded.insert({pu, pv});
                }
            }
        }

        // (6) Max-cut = all edges not excluded
        py::set<std::pair<node_t, node_t>> cut_edges;
        for (const auto& e : G.edges()) {
            auto [u, v] = e;
            if (u > v) std::swap(u, v);
            if (!excluded.count({u, v})) {
                cut_edges.insert(e);
            }
        }
        return cut_edges;
    }

}  // namespace detail

// ===================================================================
// Public API
// ===================================================================

/**
 * @brief Solve MAX-CUT for a planar graph using Hadlock's algorithm.
 *
 * This overload processes the graph as-is (no decomposition).
 *
 * @param G       planar graph (must provide `edges()`, node type `node_t`)
 * @param weight  callable `weight(u, v) -> int`
 * @param faces   list of faces, each a cyclic node sequence
 * @return        set of edges belonging to the maximum cut
 */
template <typename Graph, typename WeightFunc>
auto solve_hadlock_max_cut(const Graph& G, WeightFunc weight,
                           const std::vector<std::vector<typename Graph::node_t>>& faces)
    -> py::set<std::pair<typename Graph::node_t, typename Graph::node_t>> {
    return detail::solve_hadlock_component(G, weight, faces);
}

/**
 * @brief Solve MAX-CUT using biconnected component decomposition for speed.
 *
 * The graph is first decomposed into biconnected components (blocks).
 * MAX-CUT is solved independently per block (each with its own faces),
 * and the results are unioned.  This is significantly faster because
 * all-pairs shortest paths and MWPM are computed on smaller dual graphs.
 *
 * @param G                planar graph
 * @param weight           callable `weight(u, v) -> int`
 * @param component_faces  vector of face-lists, one per biconnected
 *                         component.  `component_faces[i]` is the list
 *                         of face-boundary node sequences for the i-th
 *                         biconnected component.
 * @return                 set of edges belonging to the maximum cut
 */
template <typename Graph, typename WeightFunc> auto solve_hadlock_max_cut(
    const Graph& G, WeightFunc weight,
    const std::vector<std::vector<std::vector<typename Graph::node_t>>>& component_faces)
    -> py::set<std::pair<typename Graph::node_t, typename Graph::node_t>> {
    using node_t = typename Graph::node_t;
    using edge_t = std::pair<node_t, node_t>;

    // Decompose into biconnected components
    auto comp_nodes = detail::biconnected_components(G);

    if (comp_nodes.size() != component_faces.size()) {
        throw xnetwork::XNetworkAlgorithmError(
            "solve_hadlock_max_cut: component_faces count does not match the number of "
            "biconnected components");
    }
    const auto n_comps = comp_nodes.size();

    // Components are independent (edges are disjoint), so no
    // synchronization is needed beyond collecting results.
    xnetwork::thread_pool pool;
    std::vector<std::future<py::set<edge_t>>> futures;
    futures.reserve(n_comps);

    for (size_t i = 0; i < n_comps; ++i) {
        futures.push_back(pool.enqueue([&, i]() -> py::set<edge_t> {
            const auto& comp_faces = component_faces[i];

            auto comp_weight = [&weight](node_t u, node_t v) -> int { return weight(u, v); };

            // Extract edges belonging to this component by scanning faces
            std::vector<std::pair<node_t, node_t>> comp_edges;
            for (const auto& face : comp_faces) {
                for (size_t j = 0; j < face.size(); ++j) {
                    auto u = face[j];
                    auto v = face[(j + 1) % face.size()];
                    if (u > v) std::swap(u, v);
                    edge_t e{u, v};
                    if (std::find(comp_edges.begin(), comp_edges.end(), e) == comp_edges.end()) {
                        comp_edges.push_back(e);
                    }
                }
            }

            struct CompGraph {
                using node_t = typename std::remove_reference<
                    decltype(comp_edges)>::type::value_type::first_type;
                const std::vector<std::pair<node_t, node_t>>& edge_list;
                auto edges() const { return edge_list; }
            };

            CompGraph comp_g{comp_edges};
            return detail::solve_hadlock_component(comp_g, comp_weight, comp_faces);
        }));
    }

    py::set<edge_t> cut_edges;
    for (auto& f : futures) {
        auto comp_cut = f.get();
        for (const auto& e : comp_cut) {
            cut_edges.insert(e);
        }
    }

    return cut_edges;
}

template <typename Graph, typename WeightFunc> auto validate_max_cut(
    [[maybe_unused]] const Graph& G,
    const py::set<std::pair<typename Graph::node_t, typename Graph::node_t>>& cut_edges,
    WeightFunc weight) -> std::pair<bool, int> {
    using node_t = typename Graph::node_t;

    std::map<node_t, std::vector<node_t>> cut_adj;
    int total_weight = 0;
    for (const auto& e : cut_edges) {
        cut_adj[e.first].push_back(e.second);
        cut_adj[e.second].push_back(e.first);
        total_weight += weight(e.first, e.second);
    }

    std::map<node_t, int> colour;
    bool is_bipartite = true;
    for (const auto& [start, _] : cut_adj) {
        if (colour.count(start)) continue;
        colour[start] = 1;
        std::queue<node_t> q;
        q.push(start);
        while (!q.empty() && is_bipartite) {
            auto u = q.front();
            q.pop();
            for (const auto& v : cut_adj[u]) {
                if (!colour.count(v)) {
                    colour[v] = (colour[u] == 1) ? 2 : 1;
                    q.push(v);
                } else if (colour[v] == colour[u]) {
                    is_bipartite = false;
                    break;
                }
            }
        }
    }
    return {is_bipartite, total_weight};
}

template <typename Graph>
auto validate_max_cut([[maybe_unused]] const Graph& G,
                      const py::set<std::pair<typename Graph::node_t, typename Graph::node_t>>&
                          cut_edges) -> std::pair<bool, int> {
    return validate_max_cut(G, cut_edges, [](auto, auto) { return 1; });
}
