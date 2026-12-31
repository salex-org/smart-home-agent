import {inject, Injectable} from '@angular/core';
import {Router} from "@angular/router";
import {ConfirmationDialog} from "../utils/confirmation.dialog";
import {MatDialog} from "@angular/material/dialog";

type MenuCallbackFunction = () => void;

type PristineCallbackFunction = () => boolean;

export class MenuFunction {
  private _title : string;
  private _icon : string;
  private callback : MenuCallbackFunction;

  constructor(title : string, icon : string, callback : MenuCallbackFunction) {
    this._title = title;
    this._icon = icon;
    this.callback = callback;
  }

  get title(): string {
    return this._title;
  }

  get icon(): string {
    return this._icon;
  }

  call() {
    this.callback();
  }
}

@Injectable({
  providedIn: "root"
})
export class MenuService {
  private _showFuncs : boolean;
  private _subdialog : boolean;
  private _pristineCallback : PristineCallbackFunction;
  private _backRoute : string;
  private _title : string;
  private _icon : string;
  private _funcs : MenuFunction[];

  constructor() {
    this._funcs = [];
    this._title = "Unnamed";
    this._icon = "warning";
    this._subdialog = false;
    this._showFuncs = true;
    this._pristineCallback = () => true;
    this._backRoute = "";
  }

  public initMain(title : string, icon : string, showFuncs : boolean, funcs : MenuFunction[]) : void {
    this._subdialog = false;
    this._pristineCallback = () => true;
    this._backRoute = "";
    this._title = title;
    this._icon  = icon;
    this._funcs = funcs;
    this._showFuncs = showFuncs;
  }

  public initSub(title : string, pristineCallback : PristineCallbackFunction, backRoute : string, showFuncs : boolean, funcs : MenuFunction[]) : void {
    this._subdialog = true;
    this._pristineCallback = pristineCallback;
    this._backRoute = backRoute;
    this._title = title;
    this._icon  = "arrow_back_ios";
    this._funcs = funcs;
    this._showFuncs = showFuncs;
  }

  get subdialog(): boolean {
    return this._subdialog;
  }

  get showFuncs(): boolean {
    return this._showFuncs;
  }

  set showFuncs(value: boolean) {
    this._showFuncs = value;
  }

  get title(): string {
    return this._title;
  }

  get icon(): string {
    return this._icon;
  }

  get funcs(): MenuFunction[] {
    return this._funcs;
  }

  get pristineCallback(): PristineCallbackFunction {
    return this._pristineCallback;
  }

  get backRoute(): string {
    return this._backRoute;
  }
}
