void NSEEL_HOSTSTUB_EnterMutex() { }
void NSEEL_HOSTSTUB_LeaveMutex() { }
#include "../jdsp_header.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Each compiled program owns its accepted host values. */
struct LiveProgParameterOverride
{
    struct LiveProgParameterOverride *next;
    float value;
    char name[];
};
#ifdef JDSP_TEST_HOOKS
static _Thread_local int liveProgFailOverrideAllocation;
void LiveProgFailNextOverrideAllocationForTests(void)
{
    liveProgFailOverrideAllocation = 1;
}
#endif

enum
{
	LIVEPROG_SECTION_NONE = -1,
	LIVEPROG_SECTION_INIT,
	LIVEPROG_SECTION_SLIDER,
	LIVEPROG_SECTION_BLOCK,
	LIVEPROG_SECTION_SAMPLE,
	LIVEPROG_SECTION_COUNT,
	LIVEPROG_SECTION_OTHER
};

typedef struct
{
	const char *start;
	size_t length;
	int present;
} LiveProgSourceSection;

static int LiveProgSectionAtLine(const char *line, const char *lineEnd)
{
	while (line < lineEnd && (*line == ' ' || *line == '\t'))
		line++;
	if (line >= lineEnd || *line != '@')
		return LIVEPROG_SECTION_NONE;

	const char *name = ++line;
	while (line < lineEnd && (isalnum((unsigned char)*line) || *line == '_'))
		line++;
	const size_t nameLength = (size_t)(line - name);
	if (!nameLength)
		return LIVEPROG_SECTION_NONE;

	while (line < lineEnd && (*line == ' ' || *line == '\t' || *line == '\r'))
		line++;
	if (line < lineEnd && !(line + 1 < lineEnd && line[0] == '/' && line[1] == '/'))
		return LIVEPROG_SECTION_NONE;

	if (nameLength == 4 && !strncmp(name, "init", nameLength))
		return LIVEPROG_SECTION_INIT;
	if (nameLength == 6 && !strncmp(name, "slider", nameLength))
		return LIVEPROG_SECTION_SLIDER;
	if (nameLength == 5 && !strncmp(name, "block", nameLength))
		return LIVEPROG_SECTION_BLOCK;
	if (nameLength == 6 && !strncmp(name, "sample", nameLength))
		return LIVEPROG_SECTION_SAMPLE;
	return LIVEPROG_SECTION_OTHER;
}

static int LiveProgSplitSource(const char *source, LiveProgSourceSection sections[LIVEPROG_SECTION_COUNT])
{
	memset(sections, 0, sizeof(LiveProgSourceSection) * LIVEPROG_SECTION_COUNT);
	const char *end = source + strlen(source);
	const char *line = source;
	int currentSection = LIVEPROG_SECTION_NONE;

	while (line < end)
	{
		const char *newLine = memchr(line, '\n', (size_t)(end - line));
		const char *lineEnd = newLine ? newLine : end;
		const int section = LiveProgSectionAtLine(line, lineEnd);
		if (section != LIVEPROG_SECTION_NONE)
		{
			if (currentSection >= 0 && currentSection < LIVEPROG_SECTION_COUNT)
				sections[currentSection].length = (size_t)(line - sections[currentSection].start);
			currentSection = LIVEPROG_SECTION_NONE;

			if (section >= 0 && section < LIVEPROG_SECTION_COUNT)
			{
				if (sections[section].present)
					return -6;
				sections[section].present = 1;
				sections[section].start = newLine ? newLine + 1 : end;
				currentSection = section;
			}
		}
		line = newLine ? newLine + 1 : end;
	}

	if (currentSection >= 0 && currentSection < LIVEPROG_SECTION_COUNT)
		sections[currentSection].length = (size_t)(end - sections[currentSection].start);
	return sections[LIVEPROG_SECTION_SAMPLE].present ? 1 : -2;
}

static char *LiveProgCopySection(const LiveProgSourceSection *section)
{
	if (!section->present)
		return 0;
	char *copy = (char*)calloc(section->length + 1, sizeof(char));
	if (copy && section->length)
		memcpy(copy, section->start, section->length);
	return copy;
}

static void LiveProgClearCode(LiveProg *pg)
{
	if (pg->codehandleProcess)
		NSEEL_code_free(pg->codehandleProcess);
	if (pg->codehandleBlock)
		NSEEL_code_free(pg->codehandleBlock);
	if (pg->codehandleSlider)
		NSEEL_code_free(pg->codehandleSlider);
	if (pg->codehandleInit)
		NSEEL_code_free(pg->codehandleInit);
	pg->codehandleInit = 0;
	pg->codehandleSlider = 0;
	pg->codehandleBlock = 0;
	pg->codehandleProcess = 0;
}

static void LiveProgDestroyState(LiveProg *pg)
{
    LiveProgParameterOverride *node = pg->hostOverrides;
    while (node)
    {
        LiveProgParameterOverride *next = node->next;
        free(node);
        node = next;
    }
	if (pg->vm)
	{
		LiveProgClearCode(pg);
		NSEEL_VM_free(pg->vm);
	}
	memset(pg, 0, sizeof(*pg));
}

static int LiveProgInitializeState(LiveProg *pg, float sampleRate)
{
	memset(pg, 0, sizeof(*pg));
	pg->active = 1;
	pg->vm = NSEEL_VM_alloc();
	if (!pg->vm)
		return 0;
	pg->vmFs = NSEEL_VM_regvar(pg->vm, "srate");
	pg->samplesBlock = NSEEL_VM_regvar(pg->vm, "samplesblock");
	pg->input1 = NSEEL_VM_regvar(pg->vm, "spl0");
	pg->input2 = NSEEL_VM_regvar(pg->vm, "spl1");
	if (!pg->vmFs || !pg->samplesBlock || !pg->input1 || !pg->input2)
	{
		LiveProgDestroyState(pg);
		return 0;
	}
	*pg->vmFs = sampleRate;
	*pg->samplesBlock = 0;
	return 1;
}

void LiveProgConstructor(JamesDSPLib *jdsp)
{
	LiveProgInitializeState(&jdsp->eel, jdsp->fs);
}

void LiveProgDestructor(JamesDSPLib *jdsp)
{
	LiveProgDestroyState(&jdsp->eel);
}

void LiveProgEnable(JamesDSPLib *jdsp)
{
	if (jdsp->eel.vmFs && jdsp->eel.compileSucessfully)
	{
		*jdsp->eel.vmFs = jdsp->fs;
		jdsp->liveprogEnabled = 1;
	}
	else
		jdsp->liveprogEnabled = 0;
}

void LiveProgDisable(JamesDSPLib *jdsp)
{
	jdsp->liveprogEnabled = 0;
}

static int LiveProgLoadCode(LiveProg *pg, float sampleRate, const char *codeTextInit, const char *codeTextSlider,
	const char *codeTextBlock, const char *codeTextProcess)
{
	pg->compileSucessfully = 0;
	compileContext *ctx = (compileContext*)pg->vm;
	LiveProgClearCode(pg);
	NSEEL_VM_freevars(pg->vm);
	NSEEL_init_memRegion(pg->vm);
	memset(ctx->ram_state, 0, sizeof(ctx->ram_state));
	pg->vmFs = NSEEL_VM_regvar(pg->vm, "srate");
	pg->samplesBlock = NSEEL_VM_regvar(pg->vm, "samplesblock");
	pg->input1 = NSEEL_VM_regvar(pg->vm, "spl0");
	pg->input2 = NSEEL_VM_regvar(pg->vm, "spl1");
	if (!pg->vmFs || !pg->samplesBlock || !pg->input1 || !pg->input2)
		return -7;
	*pg->vmFs = sampleRate;
	*pg->samplesBlock = 0;
	ctx->functions_common = 0;

	if (codeTextInit && *codeTextInit)
	{
		pg->codehandleInit = NSEEL_code_compile_ex(pg->vm, codeTextInit, 0,
			NSEEL_CODE_COMPILE_FLAG_COMMONFUNCS | NSEEL_CODE_COMPILE_FLAG_COMMONFUNCS_RESET);
		if (!pg->codehandleInit)
			return -1;
	}
	if (codeTextSlider && *codeTextSlider)
	{
		pg->codehandleSlider = NSEEL_code_compile(pg->vm, codeTextSlider, 0);
		if (!pg->codehandleSlider)
			return -4;
	}
	if (codeTextBlock && *codeTextBlock)
	{
		pg->codehandleBlock = NSEEL_code_compile(pg->vm, codeTextBlock, 0);
		if (!pg->codehandleBlock)
			return -5;
	}
	pg->codehandleProcess = NSEEL_code_compile(pg->vm, codeTextProcess, 0);
	if (!pg->codehandleProcess)
		return -3;

	if (pg->codehandleInit)
		NSEEL_code_execute(pg->codehandleInit);
	if (pg->codehandleSlider)
		NSEEL_code_execute(pg->codehandleSlider);
	pg->compileSucessfully = 1;
	return 1;
}

const char* checkErrorCode(int errCode)
{
	switch (errCode)
	{
	case -1:
		return "Syntax error at @init section";
	case -2:
		return "@sample section not found";
	case -3:
		return "Syntax error at @sample section";
	case -4:
		return "Syntax error at @slider section";
	case -5:
		return "Syntax error at @block section";
	case -6:
		return "Duplicate LiveProg section";
	case -7:
		return "Failed to allocate LiveProg source sections";
	default:
		return "No syntax errors detected";
	}
}

int LiveProgStringParser(JamesDSPLib *jdsp, char *eelCode, char *errorBuffer, size_t errorBufferSize)
{
	if (errorBuffer && errorBufferSize)
		errorBuffer[0] = '\0';
	LiveProgSourceSection sections[LIVEPROG_SECTION_COUNT];
	int errorMsg = LiveProgSplitSource(eelCode, sections);
	char *codeText[LIVEPROG_SECTION_COUNT] = { 0 };
	if (errorMsg > 0)
	{
		for (int i = 0; i < LIVEPROG_SECTION_COUNT; i++)
		{
			codeText[i] = LiveProgCopySection(&sections[i]);
			if (sections[i].present && !codeText[i])
			{
				errorMsg = -7;
				break;
			}
		}
		if (errorMsg > 0)
		{
			LiveProg candidate;
			if (!LiveProgInitializeState(&candidate, jdsp->fs))
				errorMsg = -7;
			else
			{
				jdsp_lock(jdsp);
				errorMsg = LiveProgLoadCode(&candidate, jdsp->fs,
					codeText[LIVEPROG_SECTION_INIT], codeText[LIVEPROG_SECTION_SLIDER],
					codeText[LIVEPROG_SECTION_BLOCK], codeText[LIVEPROG_SECTION_SAMPLE]);
				if (errorMsg > 0)
				{
					LiveProg previous = jdsp->eel;
					candidate.active = previous.active;
					jdsp->eel = candidate;
					memset(&candidate, 0, sizeof(candidate));
					LiveProgDestroyState(&previous);
				}
				else
				{
					const char *error = NSEEL_code_getcodeerror(candidate.vm);
					if (error && errorBuffer && errorBufferSize)
						snprintf(errorBuffer, errorBufferSize, "%s", error);
				}
				LiveProgDestroyState(&candidate);
				jdsp_unlock(jdsp);
			}
		}
	}
	for (int i = 0; i < LIVEPROG_SECTION_COUNT; i++)
		free(codeText[i]);
	return errorMsg;
}

typedef struct
{
    const char *name;
    float *value;
} LiveProgVariableLookup;

static int32_t LiveProgFindVariable(const char *name, float *value, void *opaque)
{
    LiveProgVariableLookup *lookup = opaque;
    if (!stricmp(name, lookup->name))
    {
        lookup->value = value;
        return 0;
    }
    return 1;
}

static float *LiveProgExistingVariable(LiveProg *pg, const char *name)
{
    LiveProgVariableLookup lookup = { name, 0 };
    NSEEL_VM_enumallvars(pg->vm, LiveProgFindVariable, &lookup);
    return lookup.value;
}

LiveProgParameterResult LiveProgSetParameter(JamesDSPLib *jdsp, const char *name, float value)
{
    if (!jdsp || !name || !*name || !isfinite(value))
        return LIVEPROG_PARAMETER_REJECTED;
    const size_t nameLength = strlen(name);
    if (nameLength > NSEEL_MAX_VARIABLE_NAMELEN ||
        !(isalpha((unsigned char)name[0]) || name[0] == '_'))
        return LIVEPROG_PARAMETER_REJECTED;
    for (size_t i = 1; i < nameLength; i++)
        if (!(isalnum((unsigned char)name[i]) || name[i] == '_'))
            return LIVEPROG_PARAMETER_REJECTED;
    if (!stricmp(name, "srate") || !stricmp(name, "samplesblock") ||
        !stricmp(name, "spl0") || !stricmp(name, "spl1"))
        return LIVEPROG_PARAMETER_REJECTED;
    jdsp_lock(jdsp);
    LiveProg *pg = &jdsp->eel;
    /* Enumeration provides case-insensitive lookup without registering names. */
    float *variable = pg->vm && pg->compileSucessfully ? LiveProgExistingVariable(pg, name) : 0;
    LiveProgParameterResult result = LIVEPROG_PARAMETER_REJECTED;
    if (!variable)
        goto done;
    if (!pg->codehandleSlider)
    {
        result = LIVEPROG_PARAMETER_RELOAD_REQUIRED;
        goto done;
    }
    LiveProgParameterOverride *node = pg->hostOverrides;
    while (node && stricmp(node->name, name))
        node = node->next;
    if (!node)
    {
#ifdef JDSP_TEST_HOOKS
        if (liveProgFailOverrideAllocation)
        {
            liveProgFailOverrideAllocation = 0;
            goto done;
        }
#endif
        node = malloc(sizeof(*node) + nameLength + 1);
        if (!node)
            goto done;
        memcpy(node->name, name, nameLength + 1);
        node->next = pg->hostOverrides;
        pg->hostOverrides = node;
    }
    node->value = value;
    *variable = value;
    NSEEL_code_execute(pg->codehandleSlider);
    result = LIVEPROG_PARAMETER_APPLIED;
done:
    jdsp_unlock(jdsp);
    return result;
}

int LiveProgRefreshSampleRatePaused(JamesDSPLib *jdsp, float effectiveRate, int force)
{
    if (!jdsp || !isfinite(effectiveRate) || effectiveRate <= 0)
        return 0;
    LiveProg *pg = &jdsp->eel;
    if (!pg->vmFs)
        return 1;
    if (*pg->vmFs == effectiveRate && !force)
        return 1;
    *pg->vmFs = effectiveRate;
    if (!pg->compileSucessfully)
        return 1;
    if (pg->codehandleInit)
        NSEEL_code_execute(pg->codehandleInit);
    for (LiveProgParameterOverride *node = pg->hostOverrides; node; node = node->next)
    {
        float *variable = LiveProgExistingVariable(pg, node->name);
        if (variable)
            *variable = node->value;
    }
    if (pg->codehandleSlider)
        NSEEL_code_execute(pg->codehandleSlider);
    return 1;
}

int LiveProgSetVariable(JamesDSPLib *jdsp, const char *name, float value)
{
    return LiveProgSetParameter(jdsp, name, value) == LIVEPROG_PARAMETER_APPLIED;
}

void LiveProgProcess(JamesDSPLib *jdsp, size_t n)
{
	LiveProg *eel = &jdsp->eel;
	if (eel->compileSucessfully && eel->active)
	{
		*eel->samplesBlock = (float)n;
		if (eel->codehandleBlock)
			NSEEL_code_execute(eel->codehandleBlock);
		for (size_t i = 0; i < n; i++)
		{
			*eel->input1 = jdsp->tmpBuffer[0][i];
			*eel->input2 = jdsp->tmpBuffer[1][i];
			NSEEL_code_execute(eel->codehandleProcess);
			if (isinf((float)*eel->input1) || isnan((float)*eel->input1))
				jdsp->tmpBuffer[0][i] = 0;
			else
				jdsp->tmpBuffer[0][i] = (float)*eel->input1;

			if (isinf((float)*eel->input2) || isnan((float)*eel->input2))
				jdsp->tmpBuffer[1][i] = 0;
			else
				jdsp->tmpBuffer[1][i] = (float)*eel->input2;
		}
	}
}
