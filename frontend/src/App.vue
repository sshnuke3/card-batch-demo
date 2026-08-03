<script setup lang="ts">
import axios from 'axios'
import { computed, onBeforeUnmount, onMounted, ref } from 'vue'

type Page = 'home' | 'quiz' | 'result'
type DataSource = 'live' | 'demo'

interface ChapterStat {
  chapter: string
  count: number
}

interface Question {
  id: number
  chapter: string
  stem: string
  options: string[]
  answer?: string
  explanation?: string
}

interface AnswerResult {
  correct: boolean
  answer: string
  explanation: string
}

interface AnswerRecord extends AnswerResult {
  selected: string
}

const api = axios.create({
  baseURL: import.meta.env.VITE_API_BASE || 'http://localhost:8001',
  timeout: 4000,
})

// 扩题专用 axios（长 timeout）
const apiLong = axios.create({
  baseURL: import.meta.env.VITE_API_BASE || 'http://localhost:8001',
  timeout: 300000,
})

const demoQuestions: Question[] = [
  {
    id: 10001,
    chapter: '股票种类与标识',
    stem: '下列关于普通股股东权利的表述，正确的是哪一项？',
    options: ['A. 可以优先于债权人获得清偿', 'B. 通常享有公司经营决策表决权', 'C. 无权参与公司利润分配', 'D. 收益率由公司事先固定'],
    answer: 'B',
    explanation: '普通股股东通常享有表决权、利润分配权等基本权利，但其清偿顺序在债权人之后，收益也不是固定的。',
  },
  {
    id: 10002,
    chapter: '股票种类与标识',
    stem: '上市公司股票名称前标注"*ST"，通常表示什么？',
    options: ['A. 公司刚刚上市', 'B. 股票暂停交易', 'C. 公司存在退市风险警示', 'D. 公司正在进行分红'],
    answer: 'C',
    explanation: '"*ST"用于提示上市公司存在退市风险，投资者需要特别关注相关公告和交易风险。',
  },
  {
    id: 10003,
    chapter: '股票交易规则',
    stem: '我国A股市场通常实行的股票交易交收制度是？',
    options: ['A. T+0', 'B. T+1', 'C. T+2', 'D. T+3'],
    answer: 'B',
    explanation: 'A股股票交易通常实行T+1制度，即当日买入的股票一般要到下一个交易日才能卖出。',
  },
  {
    id: 10004,
    chapter: '股票交易规则',
    stem: '集合竞价阶段的主要作用是什么？',
    options: ['A. 只处理大宗交易', 'B. 确定开盘价或收盘价', 'C. 取消全部未成交委托', 'D. 限制投资者报单'],
    answer: 'B',
    explanation: '集合竞价通过集中撮合申报来确定开盘价或收盘价，是证券交易价格形成的重要环节。',
  },
  {
    id: 10005,
    chapter: '基金类型',
    stem: 'ETF最典型的特点是哪一项？',
    options: ['A. 不能在交易所买卖', 'B. 只能投资债券', 'C. 可以像股票一样在交易所交易', 'D. 每年只能申购一次'],
    answer: 'C',
    explanation: 'ETF是交易型开放式指数基金，可以在交易所挂牌交易，也通常支持申购和赎回。',
  },
  {
    id: 10006,
    chapter: '基金类型',
    stem: '基金资产净值减去基金负债后得到的是？',
    options: ['A. 基金利润', 'B. 基金净资产', 'C. 基金申购费', 'D. 基金管理费'],
    answer: 'B',
    explanation: '基金资产总值减去基金负债即为基金净资产，再除以基金份额可得到基金份额净值。',
  },
  {
    id: 10007,
    chapter: '证券从业法规',
    stem: '证券从业人员知悉内幕信息后，正确的做法是？',
    options: ['A. 建议亲友提前买入', 'B. 在公开平台暗示走势', 'C. 严格保密并禁止利用信息交易', 'D. 先交易再上报'],
    answer: 'C',
    explanation: '内幕信息知情人应当严格履行保密义务，不得利用内幕信息交易，也不得泄露或建议他人交易。',
  },
  {
    id: 10008,
    chapter: '证券从业法规',
    stem: '投资者适当性管理的核心目的是什么？',
    options: ['A. 保证投资者一定获利', 'B. 将适当的产品销售给适当的投资者', 'C. 限制全部高风险产品交易', 'D. 替投资者决定买卖时点'],
    answer: 'B',
    explanation: '适当性管理强调了解客户、了解产品，并将风险等级适当的产品或服务提供给匹配的投资者。',
  },
]

const page = ref<Page>('home')
const dataSource = ref<DataSource>('demo')
const loading = ref(false)
const notice = ref('')
const chapters = ref<ChapterStat[]>([])
const quizQuestions = ref<Question[]>([])
const currentIndex = ref(0)
const selectedAnswer = ref('')
const answers = ref<Record<number, AnswerRecord>>({})
const practiceChapter = ref<string | null>(null)
const isRandomPractice = ref(false)

// 扩题相关：以 chapter 名为 key
const expanding = ref<Record<string, boolean>>({})

const currentQuestion = computed(() => quizQuestions.value[currentIndex.value])
const currentRecord = computed(() => currentQuestion.value ? answers.value[currentQuestion.value.id] : undefined)
const answeredCount = computed(() => Object.keys(answers.value).length)
const correctCount = computed(() => Object.values(answers.value).filter((item) => item.correct).length)
const wrongCount = computed(() => answeredCount.value - correctCount.value)
const accuracy = computed(() => answeredCount.value ? Math.round((correctCount.value / answeredCount.value) * 100) : 0)
const progress = computed(() => quizQuestions.value.length ? ((currentIndex.value + 1) / quizQuestions.value.length) * 100 : 0)
const modeTitle = computed(() => practiceChapter.value || (isRandomPractice.value ? '随机练习' : '综合练习'))
const totalQuestions = computed(() => chapters.value.reduce((sum, item) => sum + item.count, 0))
const wrongList = computed(() => quizQuestions.value.filter((item) => answers.value[item.id]?.correct === false))

function demoChapters(): ChapterStat[] {
  const counts = new Map<string, number>()
  demoQuestions.forEach((question) => counts.set(question.chapter, (counts.get(question.chapter) || 0) + 1))
  return Array.from(counts, ([chapter, count]) => ({ chapter, count }))
}

function shuffle<T>(items: T[]): T[] {
  const result = [...items]
  for (let i = result.length - 1; i > 0; i -= 1) {
    const j = Math.floor(Math.random() * (i + 1))
    const current = result[i] as T
    result[i] = result[j] as T
    result[j] = current
  }
  return result
}

async function loadHomeData() {
  loading.value = true
  try {
    const { data } = await api.get<ChapterStat[]>('/chapters')
    if (!data.length) throw new Error('题库为空')
    chapters.value = data
    dataSource.value = 'live'
    notice.value = ''
  } catch {
    chapters.value = demoChapters()
    dataSource.value = 'demo'
    notice.value = '当前未连接题库服务，已自动启用演示题。启动后端后刷新页面即可使用正式题库。'
  } finally {
    loading.value = false
  }
}

async function startPractice(chapter: string | null = null, random = false) {
  loading.value = true
  practiceChapter.value = chapter
  isRandomPractice.value = random

  try {
    let questions: Question[] = []
    if (dataSource.value === 'live') {
      const { data } = await api.get<Question[]>('/questions', {
        params: { chapter: chapter || undefined, limit: 500 },
      })
      questions = data
    }

    if (!questions.length) {
      questions = chapter ? demoQuestions.filter((item) => item.chapter === chapter) : [...demoQuestions]
      if (!questions.length) questions = [...demoQuestions]
      dataSource.value = 'demo'
      notice.value = '正式题库暂时不可用，本次练习使用演示题。'
    }

    quizQuestions.value = random ? shuffle(questions) : questions
    currentIndex.value = 0
    selectedAnswer.value = ''
    answers.value = {}
    page.value = 'quiz'
    window.scrollTo({ top: 0, behavior: 'smooth' })
  } catch {
    quizQuestions.value = random ? shuffle(demoQuestions) : [...demoQuestions]
    dataSource.value = 'demo'
    notice.value = '加载题库失败，本次练习已切换为演示题。'
    currentIndex.value = 0
    selectedAnswer.value = ''
    answers.value = {}
    page.value = 'quiz'
  } finally {
    loading.value = false
  }
}

async function expandChapter(chapter: ChapterStat) {
  if (dataSource.value !== 'live') {
    notice.value = '演示题库不支持扩题，请先连接正式题库（启动后端）。'
    return
  }
  if (!confirm(`确定要给「${chapter.chapter}」生成 10 道新题吗？\n大约需要 30-60 秒，期间页面可能会卡住。`)) {
    return
  }

  const loadingKey = chapter.chapter
  expanding.value = { ...expanding.value, [loadingKey]: true }

  try {
    const { data } = await apiLong.post('/expand', {
      chapter: chapter.chapter,
      count: 10,
      difficulty: 'mixed',
    })

    alert(`✅ ${data.message}\n本次入库 ${data.generated} 题，跳过 ${data.duplicates} 重复`)
    notice.value = `已为「${chapter.chapter}」新增 ${data.generated} 题，刷新页面查看。`

    await loadHomeData()
  } catch (err: any) {
    const detail = err?.response?.data?.detail || err?.message || '未知错误'
    alert('❌ 扩题失败：' + detail)
  } finally {
    expanding.value = { ...expanding.value, [loadingKey]: false }
  }
}

function optionKey(option: string, index: number): string {
  return option.match(/^([A-D])(?:[.、．:：]|\s)/i)?.[1]?.toUpperCase() || String.fromCharCode(65 + index)
}

function optionText(option: string): string {
  return option.replace(/^[A-D](?:[.、．:：]|\s)\s*/i, '')
}

function selectOption(answer: string) {
  if (currentRecord.value) return
  selectedAnswer.value = answer
}

async function submitAnswer() {
  const question = currentQuestion.value
  if (!question || !selectedAnswer.value || currentRecord.value) return

  let result: AnswerResult = {
    correct: selectedAnswer.value === question.answer,
    answer: question.answer || '',
    explanation: question.explanation || '暂无解析。',
  }

  if (dataSource.value === 'live') {
    try {
      const { data } = await api.post<AnswerResult>('/check', {
        question_id: question.id,
        user_answer: selectedAnswer.value,
      })
      result = data
    } catch {
      notice.value = '判分服务暂时不可用，已使用题目数据进行本地判分。'
    }
  }

  answers.value = {
    ...answers.value,
    [question.id]: { ...result, selected: selectedAnswer.value },
  }
}

function goToQuestion(index: number) {
  if (index < 0 || index >= quizQuestions.value.length) return
  const question = quizQuestions.value[index]
  if (!question) return
  currentIndex.value = index
  selectedAnswer.value = answers.value[question.id]?.selected || ''
  window.scrollTo({ top: 0, behavior: 'smooth' })
}

function nextQuestion() {
  if (currentIndex.value < quizQuestions.value.length - 1) {
    goToQuestion(currentIndex.value + 1)
  } else if (answeredCount.value > 0) {
    finishPractice()
  }
}

function finishPractice() {
  if (!answeredCount.value) return
  page.value = 'result'
  localStorage.setItem('securities-last-result', JSON.stringify({
    total: answeredCount.value,
    correct: correctCount.value,
    accuracy: accuracy.value,
    date: new Date().toISOString(),
  }))
  window.scrollTo({ top: 0, behavior: 'smooth' })
}

function backHome() {
  page.value = 'home'
  window.scrollTo({ top: 0, behavior: 'smooth' })
}

function reviewWrongQuestion(question: Question) {
  const index = quizQuestions.value.findIndex((item) => item.id === question.id)
  if (index >= 0) {
    page.value = 'quiz'
    goToQuestion(index)
  }
}

function optionState(answer: string): string {
  const record = currentRecord.value
  if (!record) return selectedAnswer.value === answer ? 'selected' : ''
  if (record.answer === answer) return 'correct'
  if (record.selected === answer && !record.correct) return 'wrong'
  return 'muted'
}

function handleKeyboard(event: KeyboardEvent) {
  if (page.value !== 'quiz' || !currentQuestion.value) return
  const keys = ['1', '2', '3', '4']
  const index = keys.indexOf(event.key)
  if (index >= 0 && index < currentQuestion.value.options.length) {
    const option = currentQuestion.value.options[index]
    if (option) selectOption(optionKey(option, index))
  }
  if (event.key === 'Enter') {
    if (!currentRecord.value) submitAnswer()
    else nextQuestion()
  }
}

onMounted(() => {
  loadHomeData()
  window.addEventListener('keydown', handleKeyboard)
})

onBeforeUnmount(() => window.removeEventListener('keydown', handleKeyboard))
</script>

<template>
  <div class="page-frame">
    <!-- ====================== 顶部 Header ====================== -->
    <header class="site-header">
      <div class="container header-inner">
        <button class="brand" type="button" aria-label="返回首页" @click="backHome">
          <span class="brand-mark">证</span>
          <span class="brand-text">
            <strong>证券从业资格考试题库</strong>
            <small>专业知识练习平台</small>
          </span>
        </button>
        <div class="header-status">
          <span class="status-pill" :class="dataSource">
            <span class="status-dot"></span>
            {{ dataSource === 'live' ? '正式题库' : '演示题库' }}
          </span>
        </div>
      </div>
    </header>

    <!-- ====================== 首页 ====================== -->
    <main v-if="page === 'home'" class="container home-page">
      <!-- Hero 横幅 -->
      <section class="hero">
        <div class="hero-bg-decor"></div>
        <div class="hero-grid">
          <div class="hero-copy">
            <span class="eyebrow">证券从业资格考试</span>
            <h1>
              系统练习，稳步掌握
              <em>每一个核心考点</em>
            </h1>
            <p>按章节巩固知识，结合综合练习检验成果。每道题即时判分并提供清晰解析。</p>
            <div class="hero-actions">
              <button class="btn-primary" type="button" :disabled="loading" @click="startPractice(null, false)">
                开始综合练习
              </button>
              <button class="btn-ghost" type="button" :disabled="loading" @click="startPractice(null, true)">
                随机抽题练习
              </button>
            </div>
          </div>
          <div class="hero-panel">
            <span class="panel-label">题库概况</span>
            <div class="panel-figure">
              <strong>{{ totalQuestions }}</strong>
              <span>道可练习题目</span>
            </div>
            <div class="panel-divider"></div>
            <div class="panel-meta">
              <div>
                <b>{{ chapters.length }}</b>
                <span>考试章节</span>
              </div>
              <div>
                <b>即时</b>
                <span>答案解析</span>
              </div>
            </div>
          </div>
        </div>
      </section>

      <!-- 提示条 -->
      <div v-if="notice" class="notice" role="status">
        <span class="notice-icon">i</span>
        <span>{{ notice }}</span>
      </div>

      <!-- 章节专项练习 -->
      <section class="section-block">
        <div class="section-heading">
          <div class="heading-left">
            <span class="kicker">章节专项练习</span>
            <h2>选择需要巩固的知识模块</h2>
          </div>
          <span class="heading-hint">建议按顺序完成各章节练习</span>
        </div>

        <div v-if="loading" class="loading-card">正在读取题库，请稍候……</div>
        <div v-else class="chapter-grid">
          <div
            v-for="(chapter, index) in chapters"
            :key="chapter.chapter"
            class="chapter-card"
          >
            <button
              class="chapter-main"
              type="button"
              @click="startPractice(chapter.chapter, false)"
            >
              <span class="chapter-number">{{ String(index + 1).padStart(2, '0') }}</span>
              <span class="chapter-content">
                <strong>{{ chapter.chapter }}</strong>
                <small>{{ chapter.count }}道练习题</small>
              </span>
              <span class="chapter-arrow" aria-hidden="true">
                <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <line x1="5" y1="12" x2="19" y2="12"></line>
                  <polyline points="12 5 19 12 12 19"></polyline>
                </svg>
              </span>
            </button>
            <button
              class="expand-button"
              type="button"
              :disabled="!!expanding[chapter.chapter] || dataSource !== 'live'"
              :title="dataSource !== 'live' ? '演示题库不可扩题' : 'AI 扩题（30-60 秒）'"
              @click="expandChapter(chapter)"
            >
              <span class="expand-icon" aria-hidden="true">✦</span>
              {{ expanding[chapter.chapter] ? '生成中…' : 'AI 扩题' }}
            </button>
          </div>
        </div>
      </section>

      <!-- 备考建议 -->
      <section class="guide-block">
        <div class="guide-left">
          <span class="kicker">备考建议</span>
          <h2>练习不是刷数量，<br />而是及时弄懂每一道错题</h2>
        </div>
        <ol class="guide-steps">
          <li>
            <span class="step-num">01</span>
            <div>
              <strong>先做章节练习</strong>
              <p>集中掌握单个知识模块</p>
            </div>
          </li>
          <li>
            <span class="step-num">02</span>
            <div>
              <strong>认真阅读解析</strong>
              <p>理解正确答案背后的依据</p>
            </div>
          </li>
          <li>
            <span class="step-num">03</span>
            <div>
              <strong>再做综合练习</strong>
              <p>检验不同知识点的掌握程度</p>
            </div>
          </li>
        </ol>
      </section>
    </main>

    <!-- ====================== 答题页 ====================== -->
    <main v-else-if="page === 'quiz' && currentQuestion" class="container quiz-page">
      <div class="quiz-topbar">
        <div class="topbar-left">
          <button class="text-button" type="button" @click="backHome">← 返回题库</button>
          <span class="mode-badge">{{ modeTitle }}</span>
        </div>
        <button class="btn-ghost small" type="button" :disabled="!answeredCount" @click="finishPractice">结束练习</button>
      </div>

      <section class="progress-card">
        <div class="progress-copy">
          <span>练习进度</span>
          <strong>{{ currentIndex + 1 }}<small>/{{ quizQuestions.length }}</small></strong>
        </div>
        <div class="progress-track" aria-label="练习进度">
          <span :style="{ width: `${progress}%` }"></span>
        </div>
        <div class="score-summary">
          <span>已答 {{ answeredCount }} 题</span>
          <span>答对 {{ correctCount }} 题</span>
        </div>
      </section>

      <div v-if="notice" class="notice compact" role="status">
        <span class="notice-icon">i</span><span>{{ notice }}</span>
      </div>

      <div class="quiz-layout">
        <section class="question-card">
          <div class="question-meta">
            <span class="question-type">单项选择题</span>
            <span>{{ currentQuestion.chapter }}</span>
          </div>
          <h2><span class="q-num">{{ currentIndex + 1 }}.</span>{{ currentQuestion.stem }}</h2>

          <div class="options-list" role="radiogroup" aria-label="请选择答案">
            <button
              v-for="(option, index) in currentQuestion.options"
              :key="option"
              class="option-button"
              :class="optionState(optionKey(option, index))"
              type="button"
              :aria-pressed="selectedAnswer === optionKey(option, index)"
              @click="selectOption(optionKey(option, index))"
            >
              <span class="option-key">{{ optionKey(option, index) }}</span>
              <span class="option-text">{{ optionText(option) }}</span>
              <span v-if="currentRecord?.answer === optionKey(option, index)" class="option-result">✓</span>
              <span v-else-if="currentRecord?.selected === optionKey(option, index) && !currentRecord.correct" class="option-result">×</span>
            </button>
          </div>

          <div v-if="currentRecord" class="analysis-panel" :class="currentRecord.correct ? 'success' : 'error'">
            <div class="analysis-title">
              <strong>{{ currentRecord.correct ? '回答正确' : '回答错误' }}</strong>
              <span>正确答案：{{ currentRecord.answer }}</span>
            </div>
            <div class="analysis-body">
              <b>答案解析</b>
              <p>{{ currentRecord.explanation }}</p>
            </div>
          </div>

          <div class="question-actions">
            <button class="btn-ghost small" type="button" :disabled="currentIndex === 0" @click="goToQuestion(currentIndex - 1)">上一题</button>
            <button v-if="!currentRecord" class="btn-primary small" type="button" :disabled="!selectedAnswer" @click="submitAnswer">提交答案</button>
            <button v-else class="btn-primary small" type="button" @click="nextQuestion">
              {{ currentIndex === quizQuestions.length - 1 ? '查看结果' : '下一题' }}
            </button>
          </div>
          <p v-if="!selectedAnswer && !currentRecord" class="action-tip">请选择一个答案后提交，可使用数字键 1—4 快速选择。</p>
        </section>

        <aside class="answer-sheet">
          <div class="sheet-heading">
            <strong>答题卡</strong>
            <span>{{ answeredCount }}/{{ quizQuestions.length }}</span>
          </div>
          <div class="sheet-grid">
            <button
              v-for="(question, index) in quizQuestions"
              :key="question.id"
              type="button"
              :class="{
                active: index === currentIndex,
                correct: answers[question.id]?.correct,
                wrong: answers[question.id]?.correct === false,
              }"
              @click="goToQuestion(index)"
            >{{ index + 1 }}</button>
          </div>
          <div class="sheet-legend">
            <span><i class="legend-correct"></i>正确</span>
            <span><i class="legend-wrong"></i>错误</span>
            <span><i class="legend-empty"></i>未答</span>
          </div>
        </aside>
      </div>
    </main>

    <!-- ====================== 结果页 ====================== -->
    <main v-else class="container result-page">
      <section class="result-card">
        <span class="kicker">本次练习已完成</span>
        <h1>{{ accuracy >= 80 ? '掌握得很好，请继续保持' : accuracy >= 60 ? '基础不错，还可以继续提升' : '建议回顾解析后再次练习' }}</h1>
        <div class="score-ring" :style="{ '--score': `${accuracy * 3.6}deg` }">
          <div>
            <strong>{{ accuracy }}</strong>
            <span>正确率</span>
          </div>
        </div>
        <div class="result-stats">
          <div><span>完成题目</span><strong>{{ answeredCount }}</strong></div>
          <div><span>回答正确</span><strong class="green">{{ correctCount }}</strong></div>
          <div><span>回答错误</span><strong class="red">{{ wrongCount }}</strong></div>
        </div>
        <div class="result-actions">
          <button class="btn-primary" type="button" @click="startPractice(practiceChapter, isRandomPractice)">重新练习</button>
          <button class="btn-ghost" type="button" @click="backHome">返回题库首页</button>
        </div>
      </section>

      <section v-if="wrongList.length" class="wrong-review">
        <div class="section-heading">
          <div class="heading-left">
            <span class="kicker">错题回顾</span>
            <h2>本次需要巩固的题目</h2>
          </div>
        </div>
        <button
          v-for="(question, index) in wrongList"
          :key="question.id"
          class="wrong-item"
          type="button"
          @click="reviewWrongQuestion(question)"
        >
          <span class="wrong-num">{{ String(index + 1).padStart(2, '0') }}</span>
          <strong>{{ question.stem }}</strong>
          <i>查看解析 →</i>
        </button>
      </section>
    </main>

    <!-- ====================== 底部 Footer ====================== -->
    <footer class="site-footer">
      <div class="container footer-inner">
        <span class="footer-left">证券从业资格考试题库</span>
        <span class="footer-center" aria-hidden="true">
          <span class="footer-logo">证</span>
          <span class="footer-diamond">◆</span>
        </span>
        <span class="footer-right">科学练习 · 及时反馈 · 稳步提升</span>
      </div>
    </footer>

    <div v-if="loading && page !== 'home'" class="loading-overlay" role="status">
      <span class="loader"></span>
      <p>正在准备练习……</p>
    </div>
  </div>
</template>

<style scoped>
/* ============================================================
 * 全局
 * ============================================================ */
* {
  box-sizing: border-box;
}

.page-frame {
  min-height: 100vh;
  background: #f5f3ef;
  color: #1a1a1a;
  font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", "PingFang SC",
    "Hiragino Sans GB", "Microsoft YaHei", "Helvetica Neue", Helvetica, Arial,
    sans-serif;
  -webkit-font-smoothing: antialiased;
  -moz-osx-font-smoothing: grayscale;
  display: flex;
  flex-direction: column;
}

.container {
  width: 100%;
  max-width: 1200px;
  margin: 0 auto;
  padding: 0 32px;
}

/* ============================================================
 * Header
 * ============================================================ */
.site-header {
  background: rgba(255, 255, 255, 0.85);
  backdrop-filter: saturate(180%) blur(12px);
  -webkit-backdrop-filter: saturate(180%) blur(12px);
  border-bottom: 1px solid rgba(15, 35, 70, 0.06);
  position: sticky;
  top: 0;
  z-index: 50;
}

.header-inner {
  display: flex;
  align-items: center;
  justify-content: space-between;
  height: 72px;
}

.brand {
  display: flex;
  align-items: center;
  gap: 14px;
  background: none;
  border: none;
  padding: 0;
  cursor: pointer;
  color: inherit;
  font-family: inherit;
  text-align: left;
}

.brand-mark {
  width: 44px;
  height: 44px;
  border-radius: 10px;
  background: linear-gradient(135deg, #0a2540 0%, #1e3a5f 100%);
  color: #f5d68a;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 22px;
  font-weight: 700;
  letter-spacing: -0.5px;
  box-shadow: 0 4px 12px rgba(10, 37, 64, 0.18);
}

.brand-text {
  display: flex;
  flex-direction: column;
  line-height: 1.3;
}

.brand-text strong {
  font-size: 17px;
  font-weight: 700;
  color: #0a2540;
}

.brand-text small {
  font-size: 12px;
  color: #6b7a8f;
  margin-top: 2px;
}

.header-status {
  display: flex;
  align-items: center;
}

.status-pill {
  display: inline-flex;
  align-items: center;
  gap: 8px;
  padding: 6px 14px;
  border-radius: 999px;
  font-size: 13px;
  font-weight: 500;
  background: #f3efe6;
  color: #8a6d2c;
  border: 1px solid #e6dcc1;
}

.status-pill.live {
  background: #e8f3ee;
  color: #1f7a4a;
  border-color: #c8e4d4;
}

.status-dot {
  width: 8px;
  height: 8px;
  border-radius: 50%;
  background: currentColor;
  box-shadow: 0 0 0 3px rgba(255, 255, 255, 0.6);
}

/* ============================================================
 * Hero
 * ============================================================ */
.home-page {
  flex: 1;
  padding-top: 32px;
  padding-bottom: 64px;
}

.hero {
  position: relative;
  background: linear-gradient(135deg, #0a2540 0%, #163a66 55%, #1f4b80 100%);
  border-radius: 24px;
  padding: 56px 64px;
  color: #fff;
  overflow: hidden;
  box-shadow: 0 20px 50px -20px rgba(10, 37, 64, 0.4);
}

.hero-bg-decor {
  position: absolute;
  inset: 0;
  background:
    radial-gradient(circle at 85% 30%, rgba(212, 165, 116, 0.15) 0%, transparent 45%),
    radial-gradient(circle at 10% 90%, rgba(99, 145, 198, 0.18) 0%, transparent 50%);
  pointer-events: none;
}

.hero-grid {
  position: relative;
  display: grid;
  grid-template-columns: 1.4fr 1fr;
  gap: 48px;
  align-items: center;
}

.hero-copy .eyebrow {
  display: inline-block;
  font-size: 14px;
  color: #f5d68a;
  background: rgba(245, 214, 138, 0.1);
  padding: 6px 14px;
  border-radius: 999px;
  border: 1px solid rgba(245, 214, 138, 0.3);
  margin-bottom: 20px;
  font-weight: 500;
  letter-spacing: 0.5px;
}

.hero-copy h1 {
  font-size: 52px;
  line-height: 1.18;
  font-weight: 800;
  margin: 0 0 20px 0;
  letter-spacing: -0.5px;
}

.hero-copy h1 em {
  font-style: normal;
  color: #b8d4f0;
  font-weight: 800;
}

.hero-copy p {
  font-size: 16px;
  line-height: 1.7;
  color: rgba(255, 255, 255, 0.78);
  margin: 0 0 32px 0;
  max-width: 480px;
}

.hero-actions {
  display: flex;
  gap: 14px;
  flex-wrap: wrap;
}

.btn-primary {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  background: #fff;
  color: #0a2540;
  border: none;
  padding: 14px 28px;
  border-radius: 12px;
  font-size: 15px;
  font-weight: 600;
  cursor: pointer;
  transition: all 0.2s ease;
  font-family: inherit;
  box-shadow: 0 4px 12px rgba(0, 0, 0, 0.1);
}

.btn-primary:hover:not(:disabled) {
  transform: translateY(-1px);
  box-shadow: 0 6px 18px rgba(0, 0, 0, 0.15);
}

.btn-primary:disabled {
  opacity: 0.6;
  cursor: not-allowed;
}

.btn-ghost {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  background: transparent;
  color: #fff;
  border: 1.5px solid rgba(255, 255, 255, 0.35);
  padding: 14px 28px;
  border-radius: 12px;
  font-size: 15px;
  font-weight: 600;
  cursor: pointer;
  transition: all 0.2s ease;
  font-family: inherit;
}

.btn-ghost:hover:not(:disabled) {
  background: rgba(255, 255, 255, 0.08);
  border-color: rgba(255, 255, 255, 0.6);
}

.btn-ghost:disabled {
  opacity: 0.5;
  cursor: not-allowed;
}

.btn-ghost.small,
.btn-primary.small {
  padding: 10px 20px;
  font-size: 14px;
  border-radius: 10px;
}

.btn-ghost.small {
  color: #0a2540;
  border-color: #cfd6e0;
}

.btn-ghost.small:hover:not(:disabled) {
  background: #eef1f5;
  border-color: #b6c0cf;
}

/* Hero 右侧毛玻璃面板 */
.hero-panel {
  position: relative;
  background: rgba(255, 255, 255, 0.08);
  backdrop-filter: blur(20px);
  -webkit-backdrop-filter: blur(20px);
  border: 1px solid rgba(255, 255, 255, 0.18);
  border-radius: 18px;
  padding: 32px;
  box-shadow: 0 8px 30px rgba(0, 0, 0, 0.12);
}

.panel-label {
  font-size: 14px;
  color: rgba(255, 255, 255, 0.7);
  margin-bottom: 12px;
  display: block;
}

.panel-figure {
  display: flex;
  align-items: baseline;
  gap: 12px;
  margin-bottom: 20px;
}

.panel-figure strong {
  font-size: 64px;
  font-weight: 800;
  color: #fff;
  line-height: 1;
  letter-spacing: -2px;
}

.panel-figure span {
  font-size: 15px;
  color: rgba(255, 255, 255, 0.85);
}

.panel-divider {
  height: 1px;
  background: rgba(255, 255, 255, 0.15);
  margin: 4px 0 20px 0;
}

.panel-meta {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 16px;
}

.panel-meta div {
  display: flex;
  flex-direction: column;
  gap: 4px;
}

.panel-meta b {
  font-size: 22px;
  font-weight: 700;
  color: #fff;
  line-height: 1.2;
}

.panel-meta span {
  font-size: 13px;
  color: rgba(255, 255, 255, 0.7);
}

/* ============================================================
 * 通知条
 * ============================================================ */
.notice {
  display: flex;
  align-items: center;
  gap: 12px;
  background: #eaf2fa;
  border: 1px solid #d4e3f3;
  border-radius: 12px;
  padding: 14px 20px;
  margin: 28px 0 0 0;
  color: #1e4a7e;
  font-size: 14px;
  line-height: 1.6;
}

.notice.compact {
  margin: 0 0 20px 0;
}

.notice-icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 24px;
  height: 24px;
  border-radius: 50%;
  background: #1e4a7e;
  color: #fff;
  font-style: italic;
  font-weight: 700;
  font-size: 13px;
  flex-shrink: 0;
}

/* ============================================================
 * 章节块
 * ============================================================ */
.section-block {
  margin-top: 56px;
}

.section-heading {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  margin-bottom: 28px;
  gap: 24px;
}

.heading-left {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.kicker {
  font-size: 13px;
  color: #d4a574;
  font-weight: 600;
  letter-spacing: 1px;
  text-transform: uppercase;
}

.section-heading h2 {
  font-size: 32px;
  font-weight: 700;
  color: #0a2540;
  margin: 0;
  letter-spacing: -0.5px;
  line-height: 1.3;
}

.heading-hint {
  font-size: 14px;
  color: #6b7a8f;
  white-space: nowrap;
}

.loading-card {
  background: #fff;
  border-radius: 12px;
  padding: 48px;
  text-align: center;
  color: #6b7a8f;
  font-size: 15px;
  border: 1px solid #ebe7df;
}

.chapter-grid {
  display: grid;
  grid-template-columns: repeat(2, 1fr);
  gap: 20px;
}

.chapter-card {
  display: flex;
  flex-direction: column;
  background: #fff;
  border: 1px solid #ebe7df;
  border-radius: 16px;
  overflow: hidden;
  transition: all 0.25s ease;
}

.chapter-card:hover {
  border-color: #c9b896;
  box-shadow: 0 10px 30px -10px rgba(10, 37, 64, 0.15);
  transform: translateY(-2px);
}

.chapter-main {
  display: flex;
  align-items: center;
  gap: 20px;
  padding: 24px 28px;
  background: #fff;
  border: none;
  text-align: left;
  cursor: pointer;
  font-size: inherit;
  color: inherit;
  font-family: inherit;
  width: 100%;
}

.chapter-number {
  font-size: 32px;
  font-weight: 700;
  color: #d8d3c8;
  font-family: Georgia, "Times New Roman", serif;
  font-style: italic;
  letter-spacing: -1px;
  flex-shrink: 0;
  width: 50px;
}

.chapter-content {
  flex: 1;
  display: flex;
  flex-direction: column;
  gap: 4px;
  min-width: 0;
}

.chapter-content strong {
  font-size: 17px;
  font-weight: 600;
  color: #0a2540;
  line-height: 1.4;
}

.chapter-content small {
  font-size: 13px;
  color: #6b7a8f;
}

.chapter-arrow {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 36px;
  height: 36px;
  border-radius: 50%;
  background: #f5f3ef;
  color: #0a2540;
  flex-shrink: 0;
  transition: all 0.2s ease;
}

.chapter-card:hover .chapter-arrow {
  background: #0a2540;
  color: #fff;
  transform: translateX(2px);
}

.expand-button {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  border: none;
  border-top: 1px solid #ebe7df;
  background: #faf8f3;
  color: #0a2540;
  padding: 12px;
  font-size: 13px;
  font-weight: 600;
  cursor: pointer;
  font-family: inherit;
  transition: all 0.2s ease;
}

.expand-button:hover:not(:disabled) {
  background: #0a2540;
  color: #f5d68a;
}

.expand-button:disabled {
  background: #f0ede5;
  color: #b8b3a6;
  cursor: not-allowed;
}

.expand-icon {
  font-size: 14px;
  color: #d4a574;
}

.expand-button:disabled .expand-icon {
  color: #b8b3a6;
}

/* ============================================================
 * 备考建议
 * ============================================================ */
.guide-block {
  margin-top: 64px;
  background: #efebe1;
  border-radius: 24px;
  padding: 48px 56px;
  display: grid;
  grid-template-columns: 1fr 1.1fr;
  gap: 64px;
  align-items: center;
}

.guide-left {
  display: flex;
  flex-direction: column;
  gap: 14px;
}

.guide-left h2 {
  font-size: 30px;
  font-weight: 700;
  color: #0a2540;
  margin: 0;
  line-height: 1.35;
  letter-spacing: -0.5px;
}

.guide-steps {
  list-style: none;
  margin: 0;
  padding: 0;
  display: flex;
  flex-direction: column;
  gap: 4px;
}

.guide-steps li {
  display: flex;
  align-items: flex-start;
  gap: 18px;
  padding: 18px 0;
  border-bottom: 1px solid rgba(10, 37, 64, 0.1);
}

.guide-steps li:last-child {
  border-bottom: none;
}

.step-num {
  font-size: 22px;
  font-weight: 700;
  color: #d4a574;
  font-family: Georgia, "Times New Roman", serif;
  font-style: italic;
  letter-spacing: -0.5px;
  width: 36px;
  flex-shrink: 0;
  padding-top: 2px;
}

.guide-steps li div {
  display: flex;
  flex-direction: column;
  gap: 4px;
}

.guide-steps li strong {
  font-size: 16px;
  font-weight: 600;
  color: #0a2540;
}

.guide-steps li p {
  margin: 0;
  font-size: 14px;
  color: #6b7a8f;
  line-height: 1.5;
}

/* ============================================================
 * Quiz 页
 * ============================================================ */
.quiz-page {
  flex: 1;
  padding-top: 32px;
  padding-bottom: 64px;
}

.quiz-topbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-bottom: 24px;
}

.topbar-left {
  display: flex;
  align-items: center;
  gap: 16px;
}

.text-button {
  background: none;
  border: none;
  color: #0a2540;
  font-size: 14px;
  font-weight: 500;
  cursor: pointer;
  padding: 6px 0;
  font-family: inherit;
}

.text-button:hover {
  color: #1e4a7e;
}

.mode-badge {
  background: #f0ede5;
  color: #0a2540;
  padding: 6px 14px;
  border-radius: 8px;
  font-size: 13px;
  font-weight: 600;
}

.progress-card {
  background: #fff;
  border: 1px solid #ebe7df;
  border-radius: 16px;
  padding: 24px 28px;
  margin-bottom: 24px;
}

.progress-copy {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  margin-bottom: 14px;
}

.progress-copy span {
  font-size: 13px;
  color: #6b7a8f;
}

.progress-copy strong {
  font-size: 28px;
  font-weight: 700;
  color: #0a2540;
}

.progress-copy strong small {
  font-size: 16px;
  font-weight: 500;
  color: #6b7a8f;
  margin-left: 2px;
}

.progress-track {
  width: 100%;
  height: 6px;
  background: #efebe1;
  border-radius: 3px;
  overflow: hidden;
  margin-bottom: 12px;
}

.progress-track span {
  display: block;
  height: 100%;
  background: linear-gradient(90deg, #0a2540 0%, #1e4a7e 100%);
  border-radius: 3px;
  transition: width 0.3s ease;
}

.score-summary {
  display: flex;
  gap: 24px;
  font-size: 13px;
  color: #6b7a8f;
}

.quiz-layout {
  display: grid;
  grid-template-columns: 1fr 280px;
  gap: 24px;
}

.question-card {
  background: #fff;
  border: 1px solid #ebe7df;
  border-radius: 16px;
  padding: 32px;
}

.question-meta {
  display: flex;
  align-items: center;
  gap: 12px;
  margin-bottom: 18px;
  font-size: 13px;
}

.question-type {
  background: #eaf2fa;
  color: #1e4a7e;
  padding: 4px 10px;
  border-radius: 6px;
  font-weight: 600;
}

.question-meta > span:last-child {
  color: #6b7a8f;
}

.question-card h2 {
  font-size: 22px;
  font-weight: 600;
  color: #0a2540;
  margin: 0 0 28px 0;
  line-height: 1.55;
}

.q-num {
  color: #d4a574;
  font-weight: 700;
  margin-right: 8px;
}

.options-list {
  display: flex;
  flex-direction: column;
  gap: 12px;
  margin-bottom: 24px;
}

.option-button {
  display: flex;
  align-items: center;
  gap: 14px;
  width: 100%;
  background: #faf8f3;
  border: 1.5px solid #ebe7df;
  border-radius: 12px;
  padding: 16px 20px;
  font-size: 15px;
  text-align: left;
  cursor: pointer;
  transition: all 0.2s ease;
  color: #1a1a1a;
  font-family: inherit;
  line-height: 1.5;
}

.option-button:hover:not(:disabled) {
  background: #fff;
  border-color: #1e4a7e;
}

.option-button.selected {
  background: #eaf2fa;
  border-color: #1e4a7e;
}

.option-button.correct {
  background: #e8f3ee;
  border-color: #1f7a4a;
  color: #14593a;
}

.option-button.wrong {
  background: #fbe9e7;
  border-color: #c4452f;
  color: #842417;
}

.option-button.muted {
  opacity: 0.55;
}

.option-key {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 30px;
  height: 30px;
  border-radius: 8px;
  background: #fff;
  border: 1.5px solid #d4cfc1;
  font-weight: 700;
  color: #0a2540;
  flex-shrink: 0;
  font-size: 14px;
}

.option-button.selected .option-key {
  background: #1e4a7e;
  color: #fff;
  border-color: #1e4a7e;
}

.option-button.correct .option-key {
  background: #1f7a4a;
  color: #fff;
  border-color: #1f7a4a;
}

.option-button.wrong .option-key {
  background: #c4452f;
  color: #fff;
  border-color: #c4452f;
}

.option-text {
  flex: 1;
  min-width: 0;
}

.option-result {
  font-size: 18px;
  font-weight: 700;
  flex-shrink: 0;
}

.option-button.correct .option-result {
  color: #1f7a4a;
}

.option-button.wrong .option-result {
  color: #c4452f;
}

.analysis-panel {
  border-radius: 12px;
  padding: 20px 22px;
  margin-bottom: 20px;
}

.analysis-panel.success {
  background: #e8f3ee;
  border: 1px solid #c8e4d4;
}

.analysis-panel.error {
  background: #fbe9e7;
  border: 1px solid #f0c5bb;
}

.analysis-title {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-bottom: 12px;
}

.analysis-title strong {
  font-size: 15px;
  font-weight: 700;
}

.analysis-panel.success .analysis-title strong {
  color: #14593a;
}

.analysis-panel.error .analysis-title strong {
  color: #842417;
}

.analysis-title span {
  font-size: 13px;
  color: #6b7a8f;
}

.analysis-body b {
  font-size: 13px;
  color: #0a2540;
  display: block;
  margin-bottom: 6px;
}

.analysis-body p {
  margin: 0;
  font-size: 14px;
  line-height: 1.7;
  color: #2a3447;
}

.question-actions {
  display: flex;
  gap: 12px;
  justify-content: flex-end;
  margin-top: 8px;
}

.question-actions .btn-primary {
  color: #fff;
  background: #0a2540;
}

.question-actions .btn-primary:hover:not(:disabled) {
  background: #1e4a7e;
}

.action-tip {
  margin: 12px 0 0 0;
  text-align: right;
  font-size: 12px;
  color: #6b7a8f;
}

/* 答题卡 */
.answer-sheet {
  background: #fff;
  border: 1px solid #ebe7df;
  border-radius: 16px;
  padding: 24px;
  height: fit-content;
  position: sticky;
  top: 96px;
}

.sheet-heading {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-bottom: 16px;
}

.sheet-heading strong {
  font-size: 15px;
  color: #0a2540;
}

.sheet-heading span {
  font-size: 13px;
  color: #6b7a8f;
}

.sheet-grid {
  display: grid;
  grid-template-columns: repeat(5, 1fr);
  gap: 8px;
  margin-bottom: 16px;
}

.sheet-grid button {
  aspect-ratio: 1;
  border: 1.5px solid #ebe7df;
  background: #faf8f3;
  border-radius: 8px;
  font-size: 13px;
  font-weight: 600;
  color: #0a2540;
  cursor: pointer;
  font-family: inherit;
  transition: all 0.15s ease;
}

.sheet-grid button:hover {
  border-color: #1e4a7e;
}

.sheet-grid button.active {
  background: #0a2540;
  color: #fff;
  border-color: #0a2540;
}

.sheet-grid button.correct {
  background: #e8f3ee;
  color: #14593a;
  border-color: #c8e4d4;
}

.sheet-grid button.wrong {
  background: #fbe9e7;
  color: #842417;
  border-color: #f0c5bb;
}

.sheet-legend {
  display: flex;
  flex-direction: column;
  gap: 6px;
  font-size: 12px;
  color: #6b7a8f;
  padding-top: 12px;
  border-top: 1px solid #ebe7df;
}

.sheet-legend span {
  display: flex;
  align-items: center;
  gap: 8px;
}

.legend-correct,
.legend-wrong,
.legend-empty {
  display: inline-block;
  width: 14px;
  height: 14px;
  border-radius: 4px;
}

.legend-correct {
  background: #c8e4d4;
}

.legend-wrong {
  background: #f0c5bb;
}

.legend-empty {
  background: #ebe7df;
}

/* ============================================================
 * 结果页
 * ============================================================ */
.result-page {
  flex: 1;
  padding-top: 32px;
  padding-bottom: 64px;
}

.result-card {
  background: #fff;
  border: 1px solid #ebe7df;
  border-radius: 20px;
  padding: 56px 48px;
  text-align: center;
  box-shadow: 0 10px 30px -15px rgba(10, 37, 64, 0.1);
}

.result-card .kicker {
  display: block;
  margin-bottom: 12px;
}

.result-card h1 {
  font-size: 32px;
  font-weight: 700;
  color: #0a2540;
  margin: 0 0 40px 0;
  line-height: 1.3;
}

.score-ring {
  width: 160px;
  height: 160px;
  border-radius: 50%;
  background:
    conic-gradient(#0a2540 0deg, #1e4a7e var(--score, 0deg), #efebe1 var(--score, 0deg));
  display: flex;
  align-items: center;
  justify-content: center;
  margin: 0 auto 40px auto;
  position: relative;
}

.score-ring::before {
  content: "";
  position: absolute;
  inset: 12px;
  background: #fff;
  border-radius: 50%;
}

.score-ring > div {
  position: relative;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 4px;
}

.score-ring strong {
  font-size: 48px;
  font-weight: 800;
  color: #0a2540;
  line-height: 1;
}

.score-ring span {
  font-size: 13px;
  color: #6b7a8f;
}

.result-stats {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 20px;
  max-width: 600px;
  margin: 0 auto 40px auto;
  padding: 24px 0;
  border-top: 1px solid #ebe7df;
  border-bottom: 1px solid #ebe7df;
}

.result-stats div {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.result-stats span {
  font-size: 13px;
  color: #6b7a8f;
}

.result-stats strong {
  font-size: 28px;
  font-weight: 700;
  color: #0a2540;
}

.result-stats strong.green {
  color: #1f7a4a;
}

.result-stats strong.red {
  color: #c4452f;
}

.result-actions {
  display: flex;
  gap: 14px;
  justify-content: center;
}

.result-actions .btn-primary {
  background: #0a2540;
  color: #fff;
}

.result-actions .btn-primary:hover {
  background: #1e4a7e;
}

.result-actions .btn-ghost {
  color: #0a2540;
  border-color: #cfd6e0;
}

.result-actions .btn-ghost:hover {
  background: #eef1f5;
}

/* 错题回顾 */
.wrong-review {
  margin-top: 48px;
}

.wrong-review .section-heading {
  margin-bottom: 24px;
}

.wrong-item {
  display: flex;
  align-items: center;
  gap: 20px;
  width: 100%;
  background: #fff;
  border: 1px solid #ebe7df;
  border-radius: 12px;
  padding: 18px 24px;
  margin-bottom: 12px;
  cursor: pointer;
  text-align: left;
  font-family: inherit;
  color: inherit;
  transition: all 0.2s ease;
}

.wrong-item:hover {
  border-color: #c4452f;
  background: #fff8f6;
}

.wrong-num {
  font-size: 18px;
  font-weight: 700;
  color: #c4452f;
  font-family: Georgia, "Times New Roman", serif;
  font-style: italic;
  width: 40px;
  flex-shrink: 0;
}

.wrong-item strong {
  flex: 1;
  font-size: 15px;
  font-weight: 500;
  color: #0a2540;
  line-height: 1.5;
}

.wrong-item i {
  font-style: normal;
  font-size: 13px;
  color: #1e4a7e;
  font-weight: 600;
  flex-shrink: 0;
}

/* ============================================================
 * Footer
 * ============================================================ */
.site-footer {
  background: #fff;
  border-top: 1px solid #ebe7df;
  margin-top: 64px;
}

.footer-inner {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 24px 32px;
  font-size: 13px;
  color: #6b7a8f;
}

.footer-center {
  display: flex;
  align-items: center;
  gap: 8px;
}

.footer-logo {
  width: 28px;
  height: 28px;
  border-radius: 6px;
  background: linear-gradient(135deg, #0a2540 0%, #1e3a5f 100%);
  color: #f5d68a;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 14px;
  font-weight: 700;
}

.footer-diamond {
  color: #d4a574;
  font-size: 16px;
}

/* ============================================================
 * Loading 浮层
 * ============================================================ */
.loading-overlay {
  position: fixed;
  inset: 0;
  background: rgba(10, 37, 64, 0.4);
  backdrop-filter: blur(4px);
  -webkit-backdrop-filter: blur(4px);
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 16px;
  z-index: 100;
  color: #fff;
  font-size: 15px;
}

.loader {
  width: 40px;
  height: 40px;
  border: 3px solid rgba(255, 255, 255, 0.2);
  border-top-color: #fff;
  border-radius: 50%;
  animation: spin 0.8s linear infinite;
}

@keyframes spin {
  to { transform: rotate(360deg); }
}

/* ============================================================
 * 响应式
 * ============================================================ */
@media (max-width: 900px) {
  .container { padding: 0 20px; }
  .hero { padding: 36px 28px; border-radius: 18px; }
  .hero-grid { grid-template-columns: 1fr; gap: 32px; }
  .hero-copy h1 { font-size: 36px; }
  .panel-figure strong { font-size: 48px; }
  .chapter-grid { grid-template-columns: 1fr; }
  .guide-block { grid-template-columns: 1fr; padding: 32px 28px; gap: 32px; }
  .quiz-layout { grid-template-columns: 1fr; }
  .answer-sheet { position: static; }
  .section-heading { flex-direction: column; align-items: flex-start; }
  .heading-hint { white-space: normal; }
  .footer-inner { flex-direction: column; gap: 12px; padding: 20px; }
}
</style>
