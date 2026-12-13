import json
import os
import sys

SRC = sys.argv[1]
OUT = sys.argv[2]


def load(name):
    with open(os.path.join(SRC, name)) as f:
        return json.load(f)


def get(obj, *path):
    for key in path:
        obj = obj[key]
    return obj


def trim_search_row(row):
    r = row["musicTwoColumnItemRenderer"]
    keep = {}
    for key in ("title", "subtitle"):
        if key in r:
            keep[key] = r[key]
    thumbs = get(r, "thumbnail", "musicThumbnailRenderer", "thumbnail", "thumbnails")
    keep["thumbnail"] = {"musicThumbnailRenderer": {"thumbnail": {"thumbnails": thumbs}}}
    video_id = get(r, "navigationEndpoint", "watchEndpoint", "videoId")
    keep["navigationEndpoint"] = {"watchEndpoint": {"videoId": video_id}}
    return {"musicTwoColumnItemRenderer": keep}


def build_search():
    s = load("search_android.json")
    shelf = get(s, "contents", "tabbedSearchResultsRenderer", "tabs", 0, "tabRenderer",
                "content", "sectionListRenderer", "contents", 0, "musicShelfRenderer")
    rows = [trim_search_row(r) for r in shelf["contents"][:4]
            if "musicTwoColumnItemRenderer" in r]
    renderer = {"contents": rows}
    cont = shelf.get("continuations")
    if cont:
        renderer["continuations"] = [{"nextContinuationData": {
            "continuation": cont[0]["nextContinuationData"]["continuation"]}}]
    section = {"musicShelfRenderer": renderer}
    tab = {"tabRenderer": {"content": {"sectionListRenderer": {"contents": [section]}}}}
    contents = {"tabbedSearchResultsRenderer": {"tabs": [tab]}}
    fixture = {"responseContext": {"visitorData": s["responseContext"]["visitorData"]},
               "contents": contents}
    write("search_songs.json", fixture)


def trim_panel_row(item):
    r = item["playlistPanelVideoRenderer"]
    keep = {"videoId": r["videoId"]}
    if "title" in r:
        keep["title"] = {"runs": r["title"]["runs"]}
    if "longBylineText" in r:
        keep["longBylineText"] = {"runs": r["longBylineText"]["runs"]}
    if "lengthText" in r:
        text = r["lengthText"]
        if "simpleText" in text:
            keep["lengthText"] = {"simpleText": text["simpleText"]}
        elif "runs" in text:
            keep["lengthText"] = {"runs": text["runs"]}
    if "thumbnail" in r:
        keep["thumbnail"] = {"thumbnails": r["thumbnail"]["thumbnails"]}
    return {"playlistPanelVideoRenderer": keep}


def build_queue():
    n = load("next_android2.json")
    pp = get(n, "contents", "singleColumnMusicWatchNextResultsRenderer", "tabbedRenderer",
             "watchNextTabbedResultsRenderer", "tabs", 0, "tabRenderer", "content",
             "musicQueueRenderer", "content", "playlistPanelRenderer")
    rows = [trim_panel_row(i) for i in pp["contents"]
            if "playlistPanelVideoRenderer" in i][:4]
    panel = {"contents": rows, "isInfinite": True}
    tab = {"tabRenderer": {"content": {"musicQueueRenderer": {"content": {
        "playlistPanelRenderer": panel}}}}}
    tabs = {"tabs": [tab]}
    watch = {"contents": {"singleColumnMusicWatchNextResultsRenderer": {
        "tabbedRenderer": {"watchNextTabbedResultsRenderer": tabs}}}}
    watch["responseContext"] = {"visitorData": n["responseContext"]["visitorData"]}
    write("watch_queue.json", watch)


def trim_element_section(section):
    data = get(section, "itemSectionRenderer", "contents", 0, "elementRenderer",
               "newElement", "type", "componentType", "model",
               "musicListItemWrapperModel", "musicListItemData")
    video_id = get(data, "onTap", "innertubeCommand", "watchEndpoint", "videoId")
    item = {
        "title": data["title"],
        "subtitle": data["subtitle"],
        "onTap": {"innertubeCommand": {"watchEndpoint": {"videoId": video_id}}},
    }
    model = {"musicListItemWrapperModel": {"musicListItemData": item}}
    component = {"type": {"componentType": {"model": model}}}
    element = {"elementRenderer": {"newElement": component}}
    return {"itemSectionRenderer": {"contents": [element]}}


def build_browse():
    b = load("browse_android.json")
    header = b["header"]["musicElementHeaderRenderer"]
    sections = get(b, "contents", "singleColumnBrowseResultsRenderer", "tabs", 0,
                   "tabRenderer", "content", "sectionListRenderer", "contents")
    tabs = {"tabs": [{"tabRenderer": {"content": {"sectionListRenderer": {
        "contents": [trim_element_section(s) for s in sections[:4]]}}}}]}
    contents = {"singleColumnBrowseResultsRenderer": tabs}
    fixture = {
        "responseContext": {"visitorData": b["responseContext"]["visitorData"]},
        "header": {"musicElementHeaderRenderer": {"title": header["title"]}},
        "contents": contents,
    }
    write("browse_album.json", fixture)


def build_search_page2():
    s = load("search_cont.json")
    shelf = get(s, "continuationContents", "musicShelfContinuation")
    rows = [trim_search_row(r) for r in shelf["contents"][:2]
            if "musicTwoColumnItemRenderer" in r]
    renderer = {"contents": rows}
    cont = shelf.get("continuations")
    if cont:
        renderer["continuations"] = [{"nextContinuationData": {
            "continuation": cont[0]["nextContinuationData"]["continuation"]}}]
    fixture = {
        "responseContext": {"visitorData": s["responseContext"]["visitorData"]},
        "continuationContents": {"musicShelfContinuation": renderer},
    }
    write("search_songs_page2.json", fixture)


def write(name, data):
    path = os.path.join(OUT, name)
    with open(path, "w") as f:
        json.dump(data, f, indent=1)
    print(name, os.path.getsize(path), "bytes")


build_search()
build_search_page2()
build_queue()
build_browse()
