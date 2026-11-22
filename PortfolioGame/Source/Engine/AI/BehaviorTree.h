#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Engine {
	namespace AI {
		// ビヘイビアツリー（行動の木）。上から順に条件を見て、今するべき行動を1つ選んで動かす。
		// Contextは木を動かす持ち主（黒板）。条件と行動は、持ち主のメンバー関数で書く（持ち主の値をそのまま読み書きする）。
		// 毎フレーム根から評価し直す（条件が変われば、すぐ優先の高い枝へ移る）。移った時は、それまで走っていた行動を中断して片付ける。
		// ゲームに依存しない（警備兵の木は、Game側が組み立てる）。

		enum class NodeStatus : std::uint8_t {
			Success,	// できた（条件が成り立った・行動を終えた）
			Failure,	// できなかった（条件が成り立たない・この行動はできない）
			Running,	// 行動の途中（次のフレームも続ける）
		};

		// 今走っている枝の名前の並び（根から順）。毎フレームの確保をしないよう、決まった長さで持つ。
		struct ActivePath {
			static constexpr std::size_t MaxDepth = 8;
			std::array<const char*, MaxDepth> Names{};
			std::size_t Depth = 0;

			void Clear() noexcept { Depth = 0; }
			void Push(const char* name) noexcept
			{
				if (Depth < MaxDepth) {
					Names[Depth] = name;
				}
				++Depth;
			}
			// 「戦闘態勢 > 見えている > 構えて撃つ」の形にする（表示用）。
			std::string ToString(const char* separator = " > ") const
			{
				std::string text;
				for (std::size_t i = 0; i < Depth && i < MaxDepth; ++i) {
					if (!text.empty()) {
						text += separator;
					}
					text += Names[i] ? Names[i] : "?";
				}
				return text;
			}
		};

		template <class Context>
		class Node {
		public:
			explicit Node(const char* name) noexcept : m_name(name) {}
			virtual ~Node() = default;
			Node(const Node&) = delete;
			Node& operator=(const Node&) = delete;

			// 1フレームぶん評価する。走っている（Running）か・できた／できなかったかを返す。
			// pathには、成功した・走っている枝の名前が積まれる（失敗した枝は取り除く）。
			NodeStatus Tick(Context& context, float deltaTime, ActivePath& path)
			{
				const std::size_t depth = path.Depth;
				path.Push(m_name);
				const NodeStatus status = OnTick(context, deltaTime, path);
				m_isRunning = status == NodeStatus::Running;
				if (status == NodeStatus::Failure) {
					// できなかった枝は、自分の下に積まれた名前ごと取り除く。
					path.Depth = depth;
				}
				return status;
			}
			// 走っている途中なら中断して片付ける（優先の高い枝へ移った時・木を最初からにした時）。
			void Abort(Context& context)
			{
				if (!m_isRunning) {
					return;
				}
				m_isRunning = false;
				OnAbort(context);
			}
			const char* GetName() const noexcept { return m_name; }
			bool IsRunning() const noexcept { return m_isRunning; }

		protected:
			virtual NodeStatus OnTick(Context& context, float deltaTime, ActivePath& path) = 0;
			virtual void OnAbort(Context& context) { (void)context; }

		private:
			const char* m_name;
			bool m_isRunning = false;
		};

		// 子を持つ節の土台。子は木（Tree）が持ち、ここは並び順だけを持つ。
		template <class Context>
		class Composite : public Node<Context> {
		public:
			Composite(const char* name, std::vector<Node<Context>*> children) noexcept
				: Node<Context>(name), m_children(std::move(children))
			{
			}

		protected:
			// fromより後ろ（from自身は含まない）で走っている子を中断する。
			void AbortAfter(Context& context, std::size_t from)
			{
				for (std::size_t i = from + 1; i < m_children.size(); ++i) {
					m_children[i]->Abort(context);
				}
			}
			void OnAbort(Context& context) override
			{
				for (Node<Context>* child : m_children) {
					child->Abort(context);
				}
			}
			std::vector<Node<Context>*> m_children;
		};

		// 選ぶ節：子を先頭から見て、できた・走っている最初の子を採る（優先の高い順に並べる）。
		// 採った子より後ろで走っていた子は中断する（優先の高い枝へ移った）。どの子もできなければ、できなかった。
		template <class Context>
		class Selector final : public Composite<Context> {
		public:
			using Composite<Context>::Composite;

		protected:
			NodeStatus OnTick(Context& context, float deltaTime, ActivePath& path) override
			{
				for (std::size_t i = 0; i < this->m_children.size(); ++i) {
					const NodeStatus status = this->m_children[i]->Tick(context, deltaTime, path);
					if (status != NodeStatus::Failure) {
						this->AbortAfter(context, i);
						return status;
					}
				}
				return NodeStatus::Failure;
			}
		};

		// 順に行う節：子を先頭から見て、全部できればできた。途中でできなかった・走っている子があれば、そこで止める
		// （それより後ろで走っていた子は中断する）。毎フレーム先頭から見直すので、前の条件が崩れれば、後ろの行動はすぐ止まる。
		template <class Context>
		class Sequence final : public Composite<Context> {
		public:
			using Composite<Context>::Composite;

		protected:
			NodeStatus OnTick(Context& context, float deltaTime, ActivePath& path) override
			{
				for (std::size_t i = 0; i < this->m_children.size(); ++i) {
					const NodeStatus status = this->m_children[i]->Tick(context, deltaTime, path);
					if (status != NodeStatus::Success) {
						this->AbortAfter(context, i);
						return status;
					}
				}
				return NodeStatus::Success;
			}
		};

		// 条件：持ち主のメンバー関数（bool、const）が真ならできた、偽ならできなかった。
		template <class Context>
		class Condition final : public Node<Context> {
		public:
			using Function = bool (Context::*)() const;
			Condition(const char* name, Function function) noexcept : Node<Context>(name), m_function(function) {}

		protected:
			NodeStatus OnTick(Context& context, float deltaTime, ActivePath& path) override
			{
				(void)deltaTime;
				(void)path;
				return (context.*m_function)() ? NodeStatus::Success : NodeStatus::Failure;
			}

		private:
			Function m_function;
		};

		// 行動：持ち主のメンバー関数を毎フレーム呼ぶ。中断された時の片付け（無くてもよい）も、持ち主のメンバー関数で書く。
		template <class Context>
		class Action final : public Node<Context> {
		public:
			using Function = NodeStatus (Context::*)(float);
			using AbortFunction = void (Context::*)();
			Action(const char* name, Function function, AbortFunction abort = nullptr) noexcept
				: Node<Context>(name), m_function(function), m_abort(abort)
			{
			}

		protected:
			NodeStatus OnTick(Context& context, float deltaTime, ActivePath& path) override
			{
				(void)path;
				return (context.*m_function)(deltaTime);
			}
			void OnAbort(Context& context) override
			{
				if (m_abort) {
					(context.*m_abort)();
				}
			}

		private:
			Function m_function;
			AbortFunction m_abort;
		};

		// 木。節を持ち、根から評価する。節は組み立てる時に作り、以後は増やさない（毎フレームの確保をしない）。
		template <class Context>
		class Tree {
		public:
			using NodeType = Node<Context>;

			NodeType* MakeSelector(const char* name, std::initializer_list<NodeType*> children)
			{
				return Add(std::make_unique<Selector<Context>>(name, std::vector<NodeType*>(children)));
			}
			NodeType* MakeSequence(const char* name, std::initializer_list<NodeType*> children)
			{
				return Add(std::make_unique<Sequence<Context>>(name, std::vector<NodeType*>(children)));
			}
			NodeType* MakeCondition(const char* name, typename Condition<Context>::Function function)
			{
				return Add(std::make_unique<Condition<Context>>(name, function));
			}
			NodeType* MakeAction(const char* name, typename Action<Context>::Function function,
				typename Action<Context>::AbortFunction abort = nullptr)
			{
				return Add(std::make_unique<Action<Context>>(name, function, abort));
			}
			void SetRoot(NodeType* root) noexcept { m_root = root; }
			bool HasRoot() const noexcept { return m_root != nullptr; }

			// 根から1フレームぶん評価する。
			NodeStatus Tick(Context& context, float deltaTime)
			{
				m_path.Clear();
				if (!m_root) {
					return NodeStatus::Failure;
				}
				return m_root->Tick(context, deltaTime, m_path);
			}
			// 走っている行動を全部中断して、最初からにする。
			void Reset(Context& context)
			{
				if (m_root) {
					m_root->Abort(context);
				}
				m_path.Clear();
			}
			// 直前のTickで、成功した・走っている枝の名前の並び。
			const ActivePath& GetActivePath() const noexcept { return m_path; }

		private:
			NodeType* Add(std::unique_ptr<NodeType> node)
			{
				m_nodes.push_back(std::move(node));
				return m_nodes.back().get();
			}

			std::vector<std::unique_ptr<NodeType>> m_nodes;
			NodeType* m_root = nullptr;
			ActivePath m_path;
		};
	} // namespace AI
} // namespace Engine
