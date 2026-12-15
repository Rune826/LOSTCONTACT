//! @file BehaviorTree.h
//! @brief ビヘイビアツリー（行動の木）の節と木のテンプレート
//! @detail 上から順に条件を見て、今するべき行動を1つ選んで動かす。
//! Contextは木を動かす持ち主（黒板）。条件と行動は、持ち主のメンバー関数で書く（持ち主の値をそのまま読み書きする）。
//! 毎フレーム根から評価し直す（条件が変われば、すぐ優先の高い枝へ移る）。移った時は、それまで走っていた行動を中断して片付ける。
//! ゲームに依存しない（Enemyの木は、Game側が組み立てる）。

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
		//! 節を評価した結果。
		enum class NodeStatus : std::uint8_t {
			Success,	//!< できた（条件が成り立った・行動を終えた）
			Failure,	//!< できなかった（条件が成り立たない・この行動はできない）
			Running,	//!< 行動の途中（次のフレームも続ける）
		};

		//! 今走っている枝の名前の並び（根から順）。
		//! @detail 毎フレームの確保をしないよう、決まった長さで持つ。
		struct ActivePath {
			static constexpr std::size_t MaxDepth = 8;		//!< 名前を覚えておく深さの上限
			std::array<const char*, MaxDepth> Names{};		//!< 枝の名前（根から順）。MaxDepthより深い分は覚えない
			std::size_t Depth = 0;							//!< 積んだ深さ。MaxDepthを超えても数える

			//! 並びを空にする。
			void Clear() noexcept { Depth = 0; }
			//! 枝の名前を1つ積む。
			//! @detail 深さがMaxDepthを超えた分は、名前を覚えずに深さだけ数える。
			//! @param [in] name 枝の名前
			void Push(const char* name) noexcept
			{
				if (Depth < MaxDepth) {
					Names[Depth] = name;
				}
				++Depth;
			}
			//! 名前の並びを1つの文字列にする（表示用）。
			//! @detail 「`戦闘態勢 > 見えている > 構えて撃つ`」の形にする。名前がnullptrの所は「?」にする。
			//! @param [in] separator 名前の間に入れる文字列
			//! @return つないだ文字列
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

		//! ビヘイビアツリーの節の土台。
		//! @tparam Context 木を動かす持ち主（黒板）の型
		template <class Context>
		class Node {
		public:
			//! 名前を付けて作る。
			//! @param [in] name 節の名前（表示用）。文字列は節より長く残る物を渡す
			explicit Node(const char* name) noexcept : m_name(name) {}
			virtual ~Node() = default;
			Node(const Node&) = delete;
			Node& operator=(const Node&) = delete;

			//! 1フレームぶん評価する。
			//! @detail pathには、成功した・走っている枝の名前が積まれる（失敗した枝は取り除く）。
			//! @param [in,out] context   木を動かす持ち主
			//! @param [in]     deltaTime 前のフレームからの経過秒数
			//! @param [in,out] path      今走っている枝の名前の並び
			//! @return 走っている（Running）か・できた（Success）／できなかった（Failure）か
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
			//! 走っている途中なら中断して片付ける。
			//! @detail 優先の高い枝へ移った時・木を最初からにした時に呼ぶ。走っていなければ何もしない。
			//! @param [in,out] context 木を動かす持ち主
			void Abort(Context& context)
			{
				if (!m_isRunning) {
					return;
				}
				m_isRunning = false;
				OnAbort(context);
			}
			//! 節の名前を返す。
			//! @return 節の名前
			const char* GetName() const noexcept { return m_name; }
			//! 直前のTickで走っている（Running）だったかを返す。
			//! @retval true  走っている途中
			//! @retval false 走っていない
			bool IsRunning() const noexcept { return m_isRunning; }

		protected:
			//! 節ごとの評価。Tickが呼ぶ。
			//! @param [in,out] context   木を動かす持ち主
			//! @param [in]     deltaTime 前のフレームからの経過秒数
			//! @param [in,out] path      今走っている枝の名前の並び
			//! @return 評価した結果
			virtual NodeStatus OnTick(Context& context, float deltaTime, ActivePath& path) = 0;
			//! 中断された時の片付け。Abortが、走っている時だけ呼ぶ。
			//! @param [in,out] context 木を動かす持ち主
			virtual void OnAbort(Context& context) { (void)context; }

		private:
			const char* m_name;			//!< 節の名前（表示用）
			bool m_isRunning = false;	//!< 直前のTickで走っている（Running）だったか
		};

		//! 子を持つ節の土台。
		//! @detail 子は木（Tree）が持ち、ここは並び順だけを持つ。
		//! @tparam Context 木を動かす持ち主（黒板）の型
		template <class Context>
		class Composite : public Node<Context> {
		public:
			//! 名前と子の並びを受け取って作る。
			//! @param [in] name     節の名前（表示用）
			//! @param [in] children 子の並び（非所有。木が持つ）
			Composite(const char* name, std::vector<Node<Context>*> children) noexcept
				: Node<Context>(name), m_children(std::move(children))
			{
			}

		protected:
			//! fromより後ろ（from自身は含まない）で走っている子を中断する。
			//! @param [in,out] context 木を動かす持ち主
			//! @param [in]     from    この位置より後ろの子を中断する
			void AbortAfter(Context& context, std::size_t from)
			{
				for (std::size_t i = from + 1; i < m_children.size(); ++i) {
					m_children[i]->Abort(context);
				}
			}
			//! 走っている子を全部中断する。
			//! @param [in,out] context 木を動かす持ち主
			void OnAbort(Context& context) override
			{
				for (Node<Context>* child : m_children) {
					child->Abort(context);
				}
			}
			std::vector<Node<Context>*> m_children;	//!< 子の並び（非所有。木が持つ）
		};

		//! 選ぶ節。子を先頭から見て、できた・走っている最初の子を採る（優先の高い順に並べる）。
		//! @detail 採った子より後ろで走っていた子は中断する（優先の高い枝へ移った）。どの子もできなければ、できなかった。
		//! @tparam Context 木を動かす持ち主（黒板）の型
		template <class Context>
		class Selector final : public Composite<Context> {
		public:
			using Composite<Context>::Composite;

		protected:
			//! 子を先頭から評価し、できた・走っている最初の子の結果を返す。
			//! @param [in,out] context   木を動かす持ち主
			//! @param [in]     deltaTime 前のフレームからの経過秒数
			//! @param [in,out] path      今走っている枝の名前の並び
			//! @return 採った子の結果。どの子もできなければFailure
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

		//! 順に行う節。子を先頭から見て、全部できればできた。
		//! @detail 途中でできなかった・走っている子があれば、そこで止める（それより後ろで走っていた子は中断する）。
		//! 毎フレーム先頭から見直すので、前の条件が崩れれば、後ろの行動はすぐ止まる。
		//! @tparam Context 木を動かす持ち主（黒板）の型
		template <class Context>
		class Sequence final : public Composite<Context> {
		public:
			using Composite<Context>::Composite;

		protected:
			//! 子を先頭から評価し、できなかった・走っている最初の子で止める。
			//! @param [in,out] context   木を動かす持ち主
			//! @param [in]     deltaTime 前のフレームからの経過秒数
			//! @param [in,out] path      今走っている枝の名前の並び
			//! @return 止めた子の結果。全部できればSuccess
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

		//! 条件の節。持ち主のメンバー関数（bool、const）が真ならできた、偽ならできなかった。
		//! @tparam Context 木を動かす持ち主（黒板）の型
		template <class Context>
		class Condition final : public Node<Context> {
		public:
			//! 条件を調べる、持ち主のメンバー関数の型。
			using Function = bool (Context::*)() const;
			//! 名前と条件の関数を受け取って作る。
			//! @param [in] name     節の名前（表示用）
			//! @param [in] function 条件を調べる、持ち主のメンバー関数
			Condition(const char* name, Function function) noexcept : Node<Context>(name), m_function(function) {}

		protected:
			//! 条件の関数を呼び、真ならSuccess、偽ならFailureを返す。
			//! @param [in,out] context   木を動かす持ち主
			//! @param [in]     deltaTime 使わない
			//! @param [in,out] path      使わない
			//! @return 条件が真ならSuccess、偽ならFailure
			NodeStatus OnTick(Context& context, float deltaTime, ActivePath& path) override
			{
				(void)deltaTime;
				(void)path;
				return (context.*m_function)() ? NodeStatus::Success : NodeStatus::Failure;
			}

		private:
			Function m_function;	//!< 条件を調べる、持ち主のメンバー関数
		};

		//! 行動の節。持ち主のメンバー関数を毎フレーム呼ぶ。
		//! @detail 中断された時の片付け（無くてもよい）も、持ち主のメンバー関数で書く。
		//! @tparam Context 木を動かす持ち主（黒板）の型
		template <class Context>
		class Action final : public Node<Context> {
		public:
			//! 行動を1フレームぶん進める、持ち主のメンバー関数の型。引数は経過秒数。
			using Function = NodeStatus (Context::*)(float);
			//! 中断された時に片付ける、持ち主のメンバー関数の型。
			using AbortFunction = void (Context::*)();
			//! 名前と行動の関数を受け取って作る。
			//! @param [in] name     節の名前（表示用）
			//! @param [in] function 行動を1フレームぶん進める、持ち主のメンバー関数
			//! @param [in] abort    中断された時に片付ける、持ち主のメンバー関数。無ければnullptr
			Action(const char* name, Function function, AbortFunction abort = nullptr) noexcept
				: Node<Context>(name), m_function(function), m_abort(abort)
			{
			}

		protected:
			//! 行動の関数を呼び、その結果を返す。
			//! @param [in,out] context   木を動かす持ち主
			//! @param [in]     deltaTime 前のフレームからの経過秒数
			//! @param [in,out] path      使わない
			//! @return 行動の関数が返した結果
			NodeStatus OnTick(Context& context, float deltaTime, ActivePath& path) override
			{
				(void)path;
				return (context.*m_function)(deltaTime);
			}
			//! 片付けの関数があれば呼ぶ。
			//! @param [in,out] context 木を動かす持ち主
			void OnAbort(Context& context) override
			{
				if (m_abort) {
					(context.*m_abort)();
				}
			}

		private:
			Function m_function;	//!< 行動を1フレームぶん進める、持ち主のメンバー関数
			AbortFunction m_abort;	//!< 中断された時に片付ける、持ち主のメンバー関数。無ければnullptr
		};

		//! 木。節を持ち、根から評価する。
		//! @detail 節は組み立てる時に作り、以後は増やさない（毎フレームの確保をしない）。
		//! @tparam Context 木を動かす持ち主（黒板）の型
		template <class Context>
		class Tree {
		public:
			//! この木の節の型。
			using NodeType = Node<Context>;

			//--------------------------------------------------------------
			//! @name 節を作る
			//! @detail 作った節は木が持つ。返すポインターは、木が残っている間使える。
			//--------------------------------------------------------------
			//!@{

			//! 選ぶ節（Selector）を作る。
			//! @param [in] name     節の名前（表示用）
			//! @param [in] children 子の並び（優先の高い順）
			//! @return 作った節
			NodeType* MakeSelector(const char* name, std::initializer_list<NodeType*> children)
			{
				return Add(std::make_unique<Selector<Context>>(name, std::vector<NodeType*>(children)));
			}
			//! 順に行う節（Sequence）を作る。
			//! @param [in] name     節の名前（表示用）
			//! @param [in] children 子の並び（行う順）
			//! @return 作った節
			NodeType* MakeSequence(const char* name, std::initializer_list<NodeType*> children)
			{
				return Add(std::make_unique<Sequence<Context>>(name, std::vector<NodeType*>(children)));
			}
			//! 条件の節（Condition）を作る。
			//! @param [in] name     節の名前（表示用）
			//! @param [in] function 条件を調べる、持ち主のメンバー関数
			//! @return 作った節
			NodeType* MakeCondition(const char* name, typename Condition<Context>::Function function)
			{
				return Add(std::make_unique<Condition<Context>>(name, function));
			}
			//! 行動の節（Action）を作る。
			//! @param [in] name     節の名前（表示用）
			//! @param [in] function 行動を1フレームぶん進める、持ち主のメンバー関数
			//! @param [in] abort    中断された時に片付ける、持ち主のメンバー関数。無ければnullptr
			//! @return 作った節
			NodeType* MakeAction(const char* name, typename Action<Context>::Function function,
				typename Action<Context>::AbortFunction abort = nullptr)
			{
				return Add(std::make_unique<Action<Context>>(name, function, abort));
			}

			//!@}

			//! 根の節を決める。
			//! @param [in] root 根にする節（この木で作った物）
			void SetRoot(NodeType* root) noexcept { m_root = root; }
			//! 根の節が決まっているかを返す。
			//! @retval true  決まっている
			//! @retval false まだ決まっていない
			bool HasRoot() const noexcept { return m_root != nullptr; }

			//! 根から1フレームぶん評価する。
			//! @param [in,out] context   木を動かす持ち主
			//! @param [in]     deltaTime 前のフレームからの経過秒数
			//! @return 根の結果。根が無ければFailure
			NodeStatus Tick(Context& context, float deltaTime)
			{
				m_path.Clear();
				if (!m_root) {
					return NodeStatus::Failure;
				}
				return m_root->Tick(context, deltaTime, m_path);
			}
			//! 走っている行動を全部中断して、最初からにする。
			//! @param [in,out] context 木を動かす持ち主
			void Reset(Context& context)
			{
				if (m_root) {
					m_root->Abort(context);
				}
				m_path.Clear();
			}
			//! 直前のTickで、成功した・走っている枝の名前の並びを返す。
			//! @return 枝の名前の並び（根から順）
			const ActivePath& GetActivePath() const noexcept { return m_path; }

		private:
			//! 節を木の持ち物へ加える。
			//! @param [in] node 加える節
			//! @return 加えた節（非所有）
			NodeType* Add(std::unique_ptr<NodeType> node)
			{
				m_nodes.push_back(std::move(node));
				return m_nodes.back().get();
			}

			std::vector<std::unique_ptr<NodeType>> m_nodes;	//!< 木が持つ全部の節
			NodeType* m_root = nullptr;						//!< 根の節（m_nodesの中の1つ）
			ActivePath m_path;								//!< 直前のTickで、成功した・走っている枝の名前の並び
		};
	} // namespace AI
} // namespace Engine
